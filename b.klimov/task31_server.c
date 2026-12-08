#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./unix_sock_31"
#define MAX_CLIENTS 64
#define BUF_SIZE 256

static volatile sig_atomic_t keep_running = 1;

static void handle_sigint(int sig)
{
    (void)sig;
    keep_running = 0;
}

int main(void)
{
    int server_fd;
    int active_clients = 0;
    struct sockaddr_un addr;
    struct pollfd fds[MAX_CLIENTS + 1];
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGINT, &sa, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 16) == -1)
    {
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    fds[0].fd = server_fd;
    fds[0].events = POLLIN;

    for (int i = 1; i <= MAX_CLIENTS; i++)
    {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
    }

    printf("[СЕРВЕР] Запущен (poll) на '%s'. Ожидание клиентов (Ctrl+C для выхода)...\n",
           SOCKET_PATH);
    fflush(stdout);

    while (keep_running)
    {
        int ready = poll(fds, MAX_CLIENTS + 1, -1);
        if (ready == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("poll");
            break;
        }

        /* 1. Новое подключение */
        if (fds[0].revents & POLLIN)
        {
            int client_fd = accept(server_fd, NULL, NULL);
            if (client_fd == -1)
            {
                perror("accept");
            }
            else
            {
                int added = 0;
                for (int i = 1; i <= MAX_CLIENTS; i++)
                {
                    if (fds[i].fd == -1)
                    {
                        fds[i].fd = client_fd;
                        fds[i].events = POLLIN;
                        active_clients++;
                        printf("[СЕРВЕР] Новый клиент подключен (fd=%d). Всего: %d\n",
                               client_fd, active_clients);
                        fflush(stdout);
                        added = 1;
                        break;
                    }
                }
                if (!added)
                {
                    fprintf(stderr, "[СЕРВЕР] Достигнут лимит клиентов.\n");
                    close(client_fd);
                }
            }
        }

        /* 2. Данные или отключение активных клиентов */
        for (int i = 1; i <= MAX_CLIENTS; i++)
        {
            int cfd = fds[i].fd;
            if (cfd == -1)
            {
                continue;
            }

            if (fds[i].revents & (POLLIN | POLLHUP | POLLERR))
            {
                char buf[BUF_SIZE];
                ssize_t bytes_read = read(cfd, buf, sizeof(buf));

                if (bytes_read <= 0)
                {
                    if (bytes_read == -1)
                    {
                        perror("read");
                    }
                    close(cfd);
                    fds[i].fd = -1;
                    active_clients--;
                    printf("[СЕРВЕР] Клиент %d отключился.\n", cfd);
                    printf("[СЕРВЕР] Осталось клиентов: %d\n", active_clients);
                    fflush(stdout);
                }
                else
                {
                    for (ssize_t j = 0; j < bytes_read; j++)
                    {
                        buf[j] = (char)toupper((unsigned char)buf[j]);
                    }
                    printf("[Клиент %d]: ", cfd);
                    fflush(stdout);
                    if (write(STDOUT_FILENO, buf, (size_t)bytes_read) == -1)
                    {
                        perror("write");
                    }
                }
            }
        }
    }

    for (int i = 0; i <= MAX_CLIENTS; i++)
    {
        if (fds[i].fd != -1)
        {
            close(fds[i].fd);
        }
    }
    unlink(SOCKET_PATH);
    printf("\n[СЕРВЕР] Остановлен.\n");

    return EXIT_SUCCESS;
}

/*
gcc -std=gnu99 -Wall -Wextra task31_server.c -o server31 -lsocket -lnsl
gcc -std=gnu99 -Wall -Wextra task32_server.c -o server32 -lsocket -lnsl
gcc -std=gnu99 -Wall -Wextra task_client.c -o client_multi -lsocket -lnsl

./server31 &
./client_multi ./unix_sock_31 client_a & ./client_multi ./unix_sock_31 client_b &

./server32 &
./client_multi ./unix_sock_32 client_a & ./client_multi ./unix_sock_32 client_b &
*/