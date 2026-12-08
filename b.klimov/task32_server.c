#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/ioctl.h>
#ifdef __sun
#include <sys/filio.h>
#endif

#define SOCKET_PATH "./unix_sock_32"
#define MAX_CLIENTS 64
#define BUF_SIZE 256

static volatile sig_atomic_t io_ready = 0;
static volatile sig_atomic_t keep_running = 1;

static void handle_sigio(int sig)
{
    (void)sig;
    io_ready = 1;
}

static void handle_sigint(int sig)
{
    (void)sig;
    keep_running = 0;
}

static int enable_async_io(int fd)
{
    if (fcntl(fd, F_SETOWN, getpid()) == -1)
    {
        perror("fcntl(F_SETOWN)");
        return -1;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
    {
        perror("fcntl(F_GETFL)");
        return -1;
    }

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
    {
        perror("fcntl(F_SETFL)");
        return -1;
    }

#ifdef FIOASYNC
    int on = 1;
    if (ioctl(fd, FIOASYNC, &on) == -1)
    {
        perror("ioctl(FIOASYNC)");
        return -1;
    }
#elif defined(O_ASYNC)
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_ASYNC) == -1)
    {
        perror("fcntl(O_ASYNC)");
        return -1;
    }
#endif

    return 0;
}

int main(void)
{
    int server_fd;
    int active_clients = 0;
    int client_fds[MAX_CLIENTS];
    struct sockaddr_un addr;
    struct sigaction sa_io, sa_int;
    sigset_t block_mask, old_mask;

    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        client_fds[i] = -1;
    }

    memset(&sa_io, 0, sizeof(sa_io));
    sa_io.sa_handler = handle_sigio;
    sigemptyset(&sa_io.sa_mask);
    if (sigaction(SIGIO, &sa_io, NULL) == -1)
    {
        perror("sigaction(SIGIO)");
        return EXIT_FAILURE;
    }

    memset(&sa_int, 0, sizeof(sa_int));
    sa_int.sa_handler = handle_sigint;
    sigemptyset(&sa_int.sa_mask);
    if (sigaction(SIGINT, &sa_int, NULL) == -1)
    {
        perror("sigaction(SIGINT)");
        return EXIT_FAILURE;
    }

    sigemptyset(&block_mask);
    sigaddset(&block_mask, SIGIO);
    if (sigprocmask(SIG_BLOCK, &block_mask, &old_mask) == -1)
    {
        perror("sigprocmask");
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

    if (enable_async_io(server_fd) == -1)
    {
        close(server_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    printf("[СЕРВЕР] Запущен (SIGIO async) на '%s'. Ожидание клиентов (Ctrl+C для выхода)...\n",
           SOCKET_PATH);
    fflush(stdout);

    while (keep_running)
    {
        while (!io_ready && keep_running)
        {
            sigsuspend(&old_mask);
        }

        if (!keep_running)
        {
            break;
        }

        io_ready = 0;

        /* 1. Принимаем все накопившиеся подключения */
        while (1)
        {
            int cfd = accept(server_fd, NULL, NULL);
            if (cfd == -1)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    break;
                }
                perror("accept");
                break;
            }

            if (enable_async_io(cfd) == -1)
            {
                close(cfd);
                continue;
            }

            int added = 0;
            for (int i = 0; i < MAX_CLIENTS; i++)
            {
                if (client_fds[i] == -1)
                {
                    client_fds[i] = cfd;
                    active_clients++;
                    printf("[СЕРВЕР] Новый клиент подключен (fd=%d). Всего: %d\n",
                           cfd, active_clients);
                    fflush(stdout);
                    added = 1;
                    break;
                }
            }

            if (!added)
            {
                fprintf(stderr, "[СЕРВЕР] Достигнут лимит клиентов.\n");
                close(cfd);
            }
        }

        /* 2. Вычитываем доступные данные от всех клиентов */
        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            int cfd = client_fds[i];
            if (cfd == -1)
            {
                continue;
            }

            char buf[BUF_SIZE];
            while (1)
            {
                ssize_t bytes_read = read(cfd, buf, sizeof(buf));
                if (bytes_read > 0)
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
                else if (bytes_read == 0)
                {
                    close(cfd);
                    client_fds[i] = -1;
                    active_clients--;
                    printf("[СЕРВЕР] Клиент %d отключился.\n", cfd);
                    printf("[СЕРВЕР] Осталось клиентов: %d\n", active_clients);
                    fflush(stdout);
                    break;
                }
                else
                {
                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                    {
                        break;
                    }
                    perror("read");
                    close(cfd);
                    client_fds[i] = -1;
                    active_clients--;
                    printf("[СЕРВЕР] Клиент %d отключился.\n", cfd);
                    printf("[СЕРВЕР] Осталось клиентов: %d\n", active_clients);
                    fflush(stdout);
                    break;
                }
            }
        }
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (client_fds[i] != -1)
        {
            close(client_fds[i]);
        }
    }
    close(server_fd);
    unlink(SOCKET_PATH);
    printf("\n[СЕРВЕР] Остановлен.\n");

    return EXIT_SUCCESS;
}