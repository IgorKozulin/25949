#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"

static void write_all(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EPIPE) {
                fprintf(stderr, "Сервер закрыл соединение.\n");
                exit(EXIT_FAILURE);
            }
            perror("write");
            exit(EXIT_FAILURE);
        }
        off += (size_t)n;
    }
}

int main(int argc, char *argv[]) {
    const char *name = (argc > 1) ? argv[1] : "client";
    int sock_fd;
    struct sockaddr_un addr;
    char buf[512];

    /* Клиент не должен падать от SIGPIPE, если сервер закрыл соединение */
    signal(SIGPIPE, SIG_IGN);

    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) { perror("socket"); exit(EXIT_FAILURE); }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect"); close(sock_fd); exit(EXIT_FAILURE);
    }

    printf("[%s] Подключено к AIO-серверу. Отправка сообщений...\n", name);

    const char *messages[] = {
        "hello from client\n",
        "this is a test message\n",
        "asynchronous io is awesome\n"
    };

    for (size_t i = 0; i < sizeof(messages) / sizeof(messages[0]); ++i) {
        int n = snprintf(buf, sizeof(buf), "[%s] %s", name, messages[i]);
        if (n > 0) {
            printf("[%s] Отправляю: %s", name, buf);
            write_all(sock_fd, buf, (size_t)n);
        }
        usleep(500000); /* 0.5 сек между отправками */
    }

    printf("[%s] Все сообщения отправлены. Закрытие соединения...\n", name);
    close(sock_fd);
    return 0;
}
