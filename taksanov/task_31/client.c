#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

static int send_all(int fd, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = write(fd, data + sent, len - sent);
        if (w == -1) {
            perror("write");
            return -1;
        }
        sent += (size_t)w;
    }
    return 0;
}

int main(int argc, char *argv[]) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "/tmp/task31_sock_%lu", (unsigned long)getuid());

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if (argc >= 3 && strcmp(argv[1], "-p") == 0) {
        // Режим для теста параллельности: шлём первую строку, ждём 2 сек, шлём вторую
        char msg[256];
        int len = snprintf(msg, sizeof(msg), "%s: part 1 (hello)\n", argv[2]);
        if (send_all(sock_fd, msg, (size_t)len) == -1) {
            close(sock_fd);
            return EXIT_FAILURE;
        }
        sleep(2);
        len = snprintf(msg, sizeof(msg), "%s: part 2 (bye)\n", argv[2]);
        if (send_all(sock_fd, msg, (size_t)len) == -1) {
            close(sock_fd);
            return EXIT_FAILURE;
        }
    } else if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            if (send_all(sock_fd, argv[i], strlen(argv[i])) == -1) {
                close(sock_fd);
                return EXIT_FAILURE;
            }
            const char *sep = (i + 1 < argc) ? " " : "\n";
            if (send_all(sock_fd, sep, 1) == -1) {
                close(sock_fd);
                return EXIT_FAILURE;
            }
        }
    } else {
        // Если без аргументов — читаем со стандартного ввода (stdin) до Ctrl+D
        char buf[256];
        ssize_t n;
        while ((n = read(STDIN_FILENO, buf, sizeof(buf))) > 0) {
            if (send_all(sock_fd, buf, (size_t)n) == -1) {
                close(sock_fd);
                return EXIT_FAILURE;
            }
        }
    }

    close(sock_fd);
    return EXIT_SUCCESS;
}
