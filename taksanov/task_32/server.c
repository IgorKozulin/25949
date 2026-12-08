#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <aio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define MAX_CLIENTS 64
#define BUF_SIZE 256

typedef struct {
    int active;
    int id;
    int fd;
    struct aiocb cb;
    char buf[BUF_SIZE];
} Client;

static volatile sig_atomic_t stop_server = 0;

void handle_stop(int sig) {
    (void)sig;
    stop_server = 1;
}

static int start_async_read(Client *c) {
    memset(&c->cb, 0, sizeof(c->cb));
    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = c->buf;
    c->cb.aio_nbytes = sizeof(c->buf);
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_NONE;

    if (aio_read(&c->cb) == -1) {
        perror("aio_read");
        return -1;
    }
    return 0;
}

int main(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_stop;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "/tmp/task32_sock_%lu", (unsigned long)getuid());

    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int flags = fcntl(server_fd, F_GETFL, 0);
    if (flags == -1 || fcntl(server_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl O_NONBLOCK");
        close(server_fd);
        return EXIT_FAILURE;
    }

    unlink(addr.sun_path);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 16) == -1) {
        perror("listen");
        close(server_fd);
        unlink(addr.sun_path);
        return EXIT_FAILURE;
    }

    printf("Async Server (POSIX AIO) listening on %s\n", addr.sun_path);
    fflush(stdout);

    Client clients[MAX_CLIENTS];
    memset(clients, 0, sizeof(clients));
    int next_client_id = 0;

    while (!stop_server) {
        int did_work = 0;

        // 1. Принимаем новые подключения без блокировки
        while (!stop_server) {
            int client_fd = accept(server_fd, NULL, NULL);
            if (client_fd == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                    perror("accept");
                }
                break;
            }

            int cflags = fcntl(client_fd, F_GETFL, 0);
            if (cflags != -1) {
#ifdef O_NDELAY
                fcntl(client_fd, F_SETFL, cflags & ~(O_NONBLOCK | O_NDELAY));
#else
                fcntl(client_fd, F_SETFL, cflags & ~O_NONBLOCK);
#endif
            }

            int slot = -1;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (!clients[i].active) {
                    slot = i;
                    break;
                }
            }

            if (slot == -1) {
                close(client_fd);
                continue;
            }

            clients[slot].active = 1;
            clients[slot].id = ++next_client_id;
            clients[slot].fd = client_fd;
            if (start_async_read(&clients[slot]) == -1) {
                close(client_fd);
                clients[slot].active = 0;
            } else {
                did_work = 1;
            }
        }

        // 2. Проверяем состояние активных асинхронных чтений
        const struct aiocb *aiocb_list[MAX_CLIENTS];
        int active_count = 0;

        for (int i = 0; i < MAX_CLIENTS && !stop_server; i++) {
            if (!clients[i].active) {
                continue;
            }

            int err = aio_error(&clients[i].cb);
            if (err == EINPROGRESS) {
                aiocb_list[active_count++] = &clients[i].cb;
                continue;
            }

            did_work = 1;

            struct timespec t_start, t_end;
            clock_gettime(CLOCK_MONOTONIC, &t_start);

            ssize_t n = aio_return(&clients[i].cb);

            if (err == 0 && n > 0) {
                for (ssize_t k = 0; k < n; k++) {
                    clients[i].buf[k] = (char)toupper((unsigned char)clients[i].buf[k]);
                }
                ssize_t out = 0;
                while (out < n) {
                    ssize_t w = write(STDOUT_FILENO, clients[i].buf + out, (size_t)(n - out));
                    if (w == -1) {
                        break;
                    }
                    out += w;
                }
                if (clients[i].buf[n - 1] != '\n') {
                    write(STDOUT_FILENO, "\n", 1);
                }

                clock_gettime(CLOCK_MONOTONIC, &t_end);

                if (clients[i].id == 1) {
                    printf("[Client #1] Characters printed: %ld\n", (long)n);
                    fflush(stdout);
                } else if (clients[i].id == 2) {
                    long long ns = (long long)(t_end.tv_sec - t_start.tv_sec) * 1000000000LL +
                                   (long long)(t_end.tv_nsec - t_start.tv_nsec);
                    printf("[Client #2] Processing time: %.3f ms (%lld ns)\n",
                           (double)ns / 1000000.0, ns);
                    fflush(stdout);
                }

                if (start_async_read(&clients[i]) == -1) {
                    close(clients[i].fd);
                    clients[i].active = 0;
                }
            } else {
                close(clients[i].fd);
                clients[i].active = 0;
            }
        }

        // 3. Ожидаем завершения AIO-операций через aio_suspend
        if (!did_work && !stop_server) {
            if (active_count > 0) {
                struct timespec ts = {0, 50000000L};
                aio_suspend(aiocb_list, active_count, &ts);
            } else {
                struct timespec ts = {0, 20000000L};
                nanosleep(&ts, NULL);
            }
        }
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            aio_cancel(clients[i].fd, &clients[i].cb);
            close(clients[i].fd);
        }
    }
    close(server_fd);
    unlink(addr.sun_path);
    printf("Async Server stopped.\n");

    return EXIT_SUCCESS;
}
