
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <aio.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define MAX_CLIENTS 100

struct client {
    int fd;
    int id;
    int active;
    int aio_pending;
    char byte;
    struct aiocb cb;
};

static volatile sig_atomic_t keep_running = 1;

static void handle_sigint(int sig) {
    (void)sig;
    keep_running = 0;
}

// Записать все данные
static int write_all(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t off = 0;

    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);

        if (n < 0) {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (n == 0) {
            errno = EIO;
            return -1;
        }

        off += (size_t)n;
    }

    return 0;
}

// Пауза в миллисекундах
static void sleep_ms(long milliseconds) {
    struct timespec ts;

    ts.tv_sec = milliseconds / 1000;
    ts.tv_nsec = (milliseconds % 1000) * 1000000L;

    while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {
        if (!keep_running)
            break;
    }
}

// Запустить AIO-чтение одного байта
static int arm_read(struct client *c) {
    if (c->aio_pending) {
        errno = EBUSY;
        return -1;
    }

    memset(&c->cb, 0, sizeof(c->cb));

    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = &c->byte;
    c->cb.aio_nbytes = 1;
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_NONE;

    if (aio_read(&c->cb) < 0)
        return -1;

    c->aio_pending = 1;

    return 0;
}

// Отключить клиента и освободить слот
static void drop_client(struct client *c, int *clients_count) {
    if (!c->active)
        return;

    if (c->aio_pending) {
        aio_cancel(c->fd, &c->cb);
        shutdown(c->fd, SHUT_RDWR);

        int err;

        while ((err = aio_error(&c->cb)) == EINPROGRESS)
            sleep_ms(1);

        aio_return(&c->cb);
        c->aio_pending = 0;
    }

    close(c->fd);

    c->fd = -1;
    c->active = 0;

    (*clients_count)--;

    printf("[СЕРВЕР] Клиент %d отключился. Осталось: %d\n",
           c->id, *clients_count);

    fflush(stdout);
}

int main(void) {
    int server_fd;
    struct sockaddr_un addr;

    struct client clients[MAX_CLIENTS];

    int clients_count = 0;
    int next_id = 1;

    // Настройка сигналов
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) < 0) {
        perror("sigaction SIGINT");
        exit(EXIT_FAILURE);
    }

    if (sigaction(SIGTERM, &sa, NULL) < 0) {
        perror("sigaction SIGTERM");
        exit(EXIT_FAILURE);
    }

    unlink(SOCKET_PATH);

    // Создание слушающего сокета
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    // Настройка адреса
    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;

    strncpy(addr.sun_path,
            SOCKET_PATH,
            sizeof(addr.sun_path) - 1);

    // Привязка сокета
    if (bind(server_fd,
             (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // Ожидание подключений
    if (listen(server_fd, 5) < 0) {
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(EXIT_FAILURE);
    }

    // Неблокирующий слушающий сокет
    int flags = fcntl(server_fd, F_GETFL, 0);

    if (flags < 0 ||
        fcntl(server_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl server_fd");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(EXIT_FAILURE);
    }

    // Инициализация массива клиентов
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].fd = -1;
        clients[i].id = 0;
        clients[i].active = 0;
        clients[i].aio_pending = 0;
    }

    printf("[СЕРВЕР] AIO-сервер запущен на %s\n", SOCKET_PATH);
    printf("[СЕРВЕР] Ctrl+C для остановки.\n");
    fflush(stdout);

    while (keep_running) {

        // Приём новых подключений
        for (;;) {
            int client_fd = accept(server_fd, NULL, NULL);

            if (client_fd < 0) {
                if (errno == EINTR)
                    continue;

                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    break;

                perror("accept");
                break;
            }

            // Клиентский сокет оставляем блокирующим
            int cflags = fcntl(client_fd, F_GETFL, 0);

            if (cflags < 0 ||
                fcntl(client_fd,
                      F_SETFL,
                      cflags & ~O_NONBLOCK) < 0) {
                perror("fcntl client_fd");
                close(client_fd);
                continue;
            }

            // Поиск свободного слота
            int slot = -1;

            for (int j = 0; j < MAX_CLIENTS; ++j) {
                if (!clients[j].active) {
                    slot = j;
                    break;
                }
            }

            if (slot == -1) {
                fprintf(stderr,
                        "[СЕРВЕР] Слишком много клиентов, fd=%d\n",
                        client_fd);

                close(client_fd);
                continue;
            }

            // Заполнение структуры клиента
            struct client *c = &clients[slot];

            c->fd = client_fd;
            c->id = next_id++;
            c->active = 1;
            c->aio_pending = 0;
            c->byte = 0;

            clients_count++;

            // Запуск асинхронного чтения
            if (arm_read(c) < 0) {
                perror("aio_read");

                close(client_fd);

                c->fd = -1;
                c->active = 0;
                c->aio_pending = 0;

                clients_count--;
                continue;
            }

            printf("[СЕРВЕР] Клиент %d подключён "
                   "(slot=%d fd=%d). Всего: %d\n",
                   c->id, slot, client_fd, clients_count);

            fflush(stdout);
        }

        // Проверка AIO-заявок
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            struct client *c = &clients[i];

            if (!c->active || !c->aio_pending)
                continue;

            int err = aio_error(&c->cb);

            if (err == EINPROGRESS)
                continue;

            // Получение результата завершённой операции
            ssize_t n = aio_return(&c->cb);

            c->aio_pending = 0;

            if (err != 0) {
                fprintf(stderr,
                        "[СЕРВЕР] Ошибка AIO клиента %d: %s\n",
                        c->id, strerror(err));

                drop_client(c, &clients_count);
                continue;
            }

            // Клиент отключился
            if (n == 0) {
                drop_client(c, &clients_count);
                continue;
            }

            if (n < 0) {
                perror("aio_return");
                drop_client(c, &clients_count);
                continue;
            }

            // Перевод байта в верхний регистр
            c->byte = (char)toupper((unsigned char)c->byte);

            // Вывод полученного байта
            if (write_all(STDOUT_FILENO, &c->byte, 1) < 0) {
                perror("write stdout");
                drop_client(c, &clients_count);
                continue;
            }

            // Чтение следующего байта
            if (arm_read(c) < 0) {
                perror("aio_read");
                drop_client(c, &clients_count);
                continue;
            }
        }

        // Пауза для снижения нагрузки на CPU
        sleep_ms(10);
    }

    // Завершение работы
    printf("\n[СЕРВЕР] Завершение работы...\n");

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active)
            drop_client(&clients[i], &clients_count);
    }

    close(server_fd);
    unlink(SOCKET_PATH);

    return 0;
}
