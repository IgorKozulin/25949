#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

int main(int argc, char *argv[])
{
    if (argc < 3)
    {
        fprintf(stderr, "Использование: %s <socket_path> <client_name>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *socket_path = argv[1];
    const char *name = argv[2];
    const char *messages[] = {
        "Hello from client!\n",
        "This is a test message.\n"
    };

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    char line[256];
    struct timespec pause_ts = {0, 200000000L}; /* 200 мс */

    for (int i = 0; i < 2; i++)
    {
        int len = snprintf(line, sizeof(line), "[%s] %s", name, messages[i]);
        if (len > 0)
        {
            if (write(sock_fd, line, (size_t)len) == -1)
            {
                perror("write");
                close(sock_fd);
                return EXIT_FAILURE;
            }
        }
        nanosleep(&pause_ts, NULL);
    }

    close(sock_fd);
    return EXIT_SUCCESS;
}