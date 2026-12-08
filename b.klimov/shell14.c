#include <sys/types.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "shell.h"

char *infile, *outfile, *appfile;
struct command cmds[MAXCMDS];
char bkgrnd;

int main(int argc, char *argv[])
{
    register int i;
    char line[1024];      /* allow large command lines */
    int ncmds;
    char prompt[50];      /* shell prompt */

    (void)argc;
    sprintf(prompt, "[%s] ", argv[0]);

    while (promptline(prompt, line, sizeof(line)) > 0) {    /* until eof */
        /* Подбираем завершившиеся фоновые процессы (чтобы не копились зомби) */
        while (waitpid(-1, NULL, WNOHANG) > 0)
            ;

        if ((ncmds = parseline(line)) <= 0)
            continue;   /* read next line */

        for (i = 0; i < ncmds; i++) {
            if (cmds[i].cmdargs[0] == NULL)
                continue;

            pid_t pid = fork();
            if (pid == -1) {
                perror("fork");
                continue;
            }

            if (pid == 0) {
                execvp(cmds[i].cmdargs[0], cmds[i].cmdargs);
                perror(cmds[i].cmdargs[0]);
                _exit(127);
            } else {
                if (bkgrnd) {
                    /* Фоновый режим: не ждём, просто печатаем PID */
                    printf("[%d]\n", (int)pid);
                } else {
                    /* Обычный режим: ждём завершения */
                    waitpid(pid, NULL, 0);
                }
            }
        }
    }

    return 0;
}

/*
gcc -std=gnu99 -Wall shell14.c parseline.c promptline.c -o sh14
*/