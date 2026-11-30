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
    char socket_path[108];
    snprintf(socket_path, sizeof(socket_path), "/tmp/task30_sock_%lu", (unsigned long)getuid());

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if (argc > 1) {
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
        const char *text =
            "Hello, Server!\n"
            "Unix Domain Socket: MiXeD cAsE 12345.\n"
            "Goodbye!\n";
        if (send_all(sock_fd, text, strlen(text)) == -1) {
            close(sock_fd);
            return EXIT_FAILURE;
        }
    }

    close(sock_fd);
    return EXIT_SUCCESS;
}
