#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "shell.h"

static int show_prompt(const char *prompt)
{
    size_t done = 0;
    size_t length = strlen(prompt);

    if (!isatty(STDIN_FILENO)) {
        return 0;
    }
    while (done < length) {
        ssize_t n = write(STDOUT_FILENO, prompt + done, length - done);

        if (n == -1 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int promptline(char *prompt, char *line, int size)
{
    int used = 0;
    int invalid = 0;

    if (size < 2 || show_prompt(prompt) == -1) {
        return -1;
    }

    for (;;) {
        char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);

        if (n == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0 || c == '\n') {
            if (n != 0 && !invalid && used > 0 &&
                line[used - 1] == '\\') {
                line[used - 1] = ' ';
                if (show_prompt("> ") == -1) {
                    return -1;
                }
                continue;
            }
            line[used] = '\0';
            if (invalid) {
                fprintf(stderr, "Input line is too long or contains NUL\n");
                return -2;
            }
            return n == 0 && used == 0 ? 0 : used + 1;
        }
        if (c == '\0' || used == size - 1) {
            invalid = 1;
        } else if (!invalid) {
            line[used++] = c;
        }
    }
}
