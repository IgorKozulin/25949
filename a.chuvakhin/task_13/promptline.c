#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "shell.h"

int promptline(char *prompt, char *line, int sizline)
{
    int n = 0;
    int too_long = 0;
    char previous = '\0';

    if (write(STDOUT_FILENO, prompt, strlen(prompt)) < 0) {
        perror("write");
        return -1;
    }

    char ch;
    ssize_t count;
    /* Leave any subsequent input available to the next command. */
    while ((count = read(STDIN_FILENO, &ch, 1)) != 0) {
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("read");
            return -1;
        }
        if (ch == '\n' && previous == '\\') {
            if (!too_long) {
                line[n - 1] = ' ';
            }
            previous = ' ';
            continue;
        }
        if (n < sizline - 1) {
            line[n++] = ch;
        } else if (ch != '\n') {
            too_long = 1;
        }
        if (ch == '\n') {
            break;
        }
        previous = ch;
    }

    line[n] = '\0';
    if (too_long) {
        fputs("line too long\n", stderr);
        /* Discard this line while letting the shell prompt again. */
        line[0] = '\0';
    }
    return n;
}
