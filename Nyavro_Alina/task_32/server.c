#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <aio.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define MAX_CLIENTS 100

struct client {
    int fd;
    int id;
    int active;
    char byte;
    struct aiocb cb;
};

static volatile sig_atomic_t keep_running = 1;

static void handle_sigint(int sig) {
    (void)sig;
    keep_running = 0;
}

/* Поставить заявку на чтение 1 байта для клиента */
static int arm_read(struct client *c) {
    memset(&c->cb, 0, sizeof(c->cb));
    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = &c->byte;
    c->cb.aio_nbytes = 1;      /* критично для Solaris: 1 байт */
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_NONE;

    if (aio_read(&c->cb) < 0) {
        if (errno == EAGAIN || errno == EINPROGRESS)
            return 0; /* нормально: заявка поставлена */
        return -1;
    }
    return 0;
}

/* Освободить слот клиента */
static void drop_client(struct client *c, int *clients_count) {
    if (!c->active) return;
    aio_cancel(c->fd, &c->cb);
    close(c->fd);
    c->fd = -1;
    c->active = 0;
    (*clients_count)--;
    printf("[СЕРВЕР] Клиент %d отключился. Осталось: %d\n", c->id, *clients_count);
    fflush(stdout);
}

int main(void) {
    int server_fd;
    struct sockaddr_un addr;
    struct client clients[MAX_CLIENTS];
    int clients_count = 0;
    int next_id = 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // 1.
    unlink(SOCKET_PATH);

    // 2.
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); exit(EXIT_FAILURE); }

    // 3.
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    // 4.
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); close(server_fd); exit(EXIT_FAILURE);
    }

    // 5.
    if (listen(server_fd, 5) < 0) {
        perror("listen"); close(server_fd); unlink(SOCKET_PATH); exit(EXIT_FAILURE);
    }

    /* Слушающий сокет - неблокирующий для удобного accept */
    int flags = fcntl(server_fd, F_GETFL, 0);
    fcntl(server_fd, F_SETFL, flags | O_NONBLOCK);

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].fd = -1;
        clients[i].active = 0;
        clients[i].id = 0;
    }

    printf("[СЕРВЕР] AIO-сервер запущен на %s\n", SOCKET_PATH);
    printf("[СЕРВЕР] Ctrl+C для остановки.\n");
    fflush(stdout);

    while (keep_running) {
        // 1. Приём подключений 
        for (;;) {
            int client_fd = accept(server_fd, NULL, NULL);
            if (client_fd < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                if (errno == EINTR) continue;
                perror("accept");
                break;
            }

            /* КРИТИЧНО для Solaris: клиентские сокеты должны быть блокирующими */
            int cflags = fcntl(client_fd, F_GETFL, 0);
            if (cflags >= 0)
                fcntl(client_fd, F_SETFL, cflags & ~O_NONBLOCK);

            int slot = -1;
            for (int j = 0; j < MAX_CLIENTS; ++j) {
                if (!clients[j].active) { slot = j; break; }
            }
            if (slot == -1) {
                fprintf(stderr, "[СЕРВЕР] Слишком много клиентов, отклоняем fd=%d\n", client_fd);
                close(client_fd);
                continue;
            }

            struct client *c = &clients[slot];
            c->fd = client_fd;
            c->id = next_id++;
            c->active = 1;
            c->byte = 0;
            clients_count++;

            if (arm_read(c) < 0) {
                perror("aio_read");
                close(client_fd);
                c->fd = -1;
                c->active = 0;
                clients_count--;
                continue;
            }

            printf("[СЕРВЕР] Клиент %d подключён (slot=%d fd=%d). Всего: %d\n",
                   c->id, slot, client_fd, clients_count);
            fflush(stdout);
        }

        /* 2. Опрос состояния AIO заявок */
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            struct client *c = &clients[i];
            if (!c->active) continue;

            int err = aio_error(&c->cb);
            if (err == EINPROGRESS || err == EAGAIN) {
                continue; /* ещё выполняется */
            }
            if (err == ECANCELED) {
                continue;
            }
            if (err != 0) {
                fprintf(stderr, "[СЕРВЕР] aio_error для клиента %d: %s\n",
                        c->id, strerror(err));
                drop_client(c, &clients_count);
                continue;
            }

            /* err == 0: операция завершена */
            ssize_t n = aio_return(&c->cb);
            if (n > 0) {
                c->byte = (char)toupper((unsigned char)c->byte);
                write(STDOUT_FILENO, &c->byte, 1);
                /* сразу ставим новую заявку для этого клиента */
                if (arm_read(c) < 0) {
                    perror("aio_read");
                    drop_client(c, &clients_count);
                }
            } else if (n == 0) {
                /* EOF - клиент отключился */
                drop_client(c, &clients_count);
            } else {
                perror("aio_return");
                drop_client(c, &clients_count);
            }
        }

        // 3. Небольшая пауза, чтобы не грузить CPU
        usleep(10000); /* 10 мс */
    }

    /* Завершение: отменяем заявки и закрываем сокеты */
    printf("\n[СЕРВЕР] Завершение работы...\n");
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active) {
            aio_cancel(clients[i].fd, &clients[i].cb);
            close(clients[i].fd);
            clients[i].fd = -1;
            clients[i].active = 0;
        }
    }
    close(server_fd);
    unlink(SOCKET_PATH);    
    return 0;
}