#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

int main(void) {
    char socket_path[108];
    snprintf(socket_path, sizeof(socket_path), "/tmp/task30_sock_%lu", (unsigned long)getuid());

    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    // Удаляем старый файл сокета, если остался от прошлого запуска
    unlink(socket_path);

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 5) == -1) {
        perror("listen");
        close(server_fd);
        unlink(socket_path);
        return EXIT_FAILURE;
    }

    printf("Server listening on %s\n", socket_path);
    fflush(stdout);

    int client_fd = accept(server_fd, NULL, NULL);
    if (client_fd == -1) {
        perror("accept");
        close(server_fd);
        unlink(socket_path);
        return EXIT_FAILURE;
    }

    char buf[256];
    ssize_t n;
    while ((n = read(client_fd, buf, sizeof(buf))) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            buf[i] = (char)toupper((unsigned char)buf[i]);
        }
        ssize_t out = 0;
        while (out < n) {
            ssize_t w = write(STDOUT_FILENO, buf + out, (size_t)(n - out));
            if (w == -1) {
                perror("write stdout");
                close(client_fd);
                close(server_fd);
                unlink(socket_path);
                return EXIT_FAILURE;
            }
            out += w;
        }
    }

    if (n == -1) {
        perror("read");
    }

    close(client_fd);
    close(server_fd);
    unlink(socket_path);

    return (n == -1) ? EXIT_FAILURE : EXIT_SUCCESS;
}
