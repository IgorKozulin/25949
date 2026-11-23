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

int main(void) {
    int sock_fd;
    struct sockaddr_un addr;

    /* Игнорируем SIGPIPE, чтобы write возвращал EPIPE вместо убийства процесса */
    signal(SIGPIPE, SIG_IGN);

    /* 1. Создаём сокет */
    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /* 2. Настраиваем адрес */
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    /* 3. Подключаемся к серверу */
    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(sock_fd);
        exit(EXIT_FAILURE);
    }

    printf("Подключено к серверу. Отправка сообщений...\n");

    /* 4. Отправляем подготовленные сообщения */
    const char *messages[] = {
        "Hello World!\n",
        "This is a Test Message!!!\n",
        "Unix domain sockets are awesome.\n"
    };

    for (size_t i = 0; i < sizeof(messages) / sizeof(messages[0]); ++i) {
        printf("[CLIENT] Отправляю: %s", messages[i]);
        write_all(sock_fd, messages[i], strlen(messages[i]));
    }

    printf("[CLIENT] Все сообщения отправлены. Закрытие соединения...\n");

    /* 5. Закрываем сокет — сервер получит EOF */
    close(sock_fd);

    return 0;
}