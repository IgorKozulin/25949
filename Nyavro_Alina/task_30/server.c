#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define BUF_SIZE 4096

static void write_all(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("write");
            exit(EXIT_FAILURE);
        }
        off += (size_t)n;
    }
}

int main(void) {
    int server_fd, client_fd;
    struct sockaddr_un addr;
    unsigned char buf[BUF_SIZE];

    /* 1. Удаляем старый файл сокета, если он есть */
    unlink(SOCKET_PATH);

    /* 2. Создаём сокет */
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /* 3. Настраиваем адрес */
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    /* 4. Привязываем сокет к файлу */
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    /* 5. Начинаем слушать */
    if (listen(server_fd, 5) < 0) {
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(EXIT_FAILURE);
    }

    printf("Сервер запущен. Ожидание подключений на %s...\n", SOCKET_PATH);
    fflush(stdout);

    /* 6. Принимаем соединение (блокируется до клиента) */
    client_fd = accept(server_fd, NULL, NULL);
    if (client_fd < 0) {
        perror("accept");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(EXIT_FAILURE);
    }

    printf("Клиент подключился!\n");
    fflush(stdout);

    /* 7. Читаем данные, переводим в верхний регистр и выводим */
    for (;;) {
        ssize_t n = read(client_fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("read");
            break;
        }
        if (n == 0) {
            /* EOF — клиент закрыл соединение */
            break;
        }

        for (ssize_t i = 0; i < n; ++i) {
            buf[i] = (unsigned char)toupper(buf[i]);
        }
        write_all(STDOUT_FILENO, buf, (size_t)n);
    }

    printf("\nКлиент отключился. Завершение работы сервера.\n");
    fflush(stdout);

    /* 8. Завершение: закрываем дескрипторы и удаляем файл сокета */
    close(client_fd);
    close(server_fd);
    unlink(SOCKET_PATH);

    return 0;
}