#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>

#include "shell.h"

int promptline(char *prompt, char *line, int sizline)
{
    int n = 0;
    ssize_t count;

    if (sizline < 2)
        return -1;

    // Выводим приглашение shell.
    write(1, prompt, strlen(prompt));

    while (n < sizline - 1)
    {
        count = read(0, line + n, 1);

        if (count < 0)
        {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (count == 0)
            break;

        ++n;
        line[n] = '\0';

        // Если строка заканчивается на \, продолжаем ввод со следующей строки.
        if (n >= 2 &&
            line[n - 2] == '\\' &&
            line[n - 1] == '\n')
        {
            line[n - 2] = ' ';
            line[n - 1] = ' ';

            continue;
        }

        if (line[n - 1] == '\n')
            break;
    }

    line[n] = '\0';

    return n;
}