#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "shell.h"

char *infile, *outfile, *appfile;
struct command cmds[MAXCMDS];
char bkgrnd;

int main(int argc, char *argv[])
{
    register int i;
    char line[1024];
    int ncmds;
    char prompt[50];

    (void)argc;

    /* PLACE SIGNAL CODE HERE */

    snprintf(prompt, sizeof(prompt), "[%s] ", argv[0]);

    while (promptline(prompt, line, sizeof(line)) > 0) {
        if ((ncmds = parseline(line)) <= 0)
            continue;

#ifdef DEBUG
        {
            int k, j;
            for (k = 0; k < ncmds; k++) {
                for (j = 0; cmds[k].cmdargs[j] != (char *) NULL; j++)
                    fprintf(stderr, "cmd[%d].cmdargs[%d] = %s\n",
                            k, j, cmds[k].cmdargs[j]);
                fprintf(stderr, "cmds[%d].cmdflag = %o\n", k, cmds[k].cmdflag);
            }
            if (infile != NULL)
                fprintf(stderr, "infile = %s\n", infile);
            if (outfile != NULL)
                fprintf(stderr, "outfile = %s\n", outfile);
            if (appfile != NULL)
                fprintf(stderr, "appfile = %s\n", appfile);
            fprintf(stderr, "bkgrnd = %d\n", (int)bkgrnd);
        }
#endif

        for (i = 0; i < ncmds; i++) {
            if (cmds[i].cmdargs[0] == NULL)
                continue;

            pid_t pid = fork();
            if (pid < 0) {
                perror("fork");
                continue;
            }

            if (pid == 0) {
                /* 1. Перенаправление ввода '<' (только для первой команды) */
                if (i == 0 && infile != NULL) {
                    int fd = open(infile, O_RDONLY);
                    if (fd == -1) {
                        perror(infile);
                        _exit(1);
                    }
                    if (dup2(fd, STDIN_FILENO) == -1) {
                        perror("dup2");
                        close(fd);
                        _exit(1);
                    }
                    close(fd);
                }

                /* 2. Перенаправление вывода '>' с перезаписью (только для последней) */
                if (i == ncmds - 1 && outfile != NULL) {
                    int fd = open(outfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                    if (fd == -1) {
                        perror(outfile);
                        _exit(1);
                    }
                    if (dup2(fd, STDOUT_FILENO) == -1) {
                        perror("dup2");
                        close(fd);
                        _exit(1);
                    }
                    close(fd);
                }

                /* 3. Перенаправление вывода '>>' с дописыванием (только для последней) */
                if (i == ncmds - 1 && appfile != NULL) {
                    int fd = open(appfile, O_WRONLY | O_CREAT | O_APPEND, 0644);
                    if (fd == -1) {
                        perror(appfile);
                        _exit(1);
                    }
                    if (dup2(fd, STDOUT_FILENO) == -1) {
                        perror("dup2");
                        close(fd);
                        _exit(1);
                    }
                    close(fd);
                }

                execvp(cmds[i].cmdargs[0], cmds[i].cmdargs);
                perror(cmds[i].cmdargs[0]);
                _exit(127);
            } else {
                /* Родительский процесс */
                if (bkgrnd) {
                    printf("[%d]\n", (int)pid);
                } else {
                    int status;
                    if (waitpid(pid, &status, 0) == -1) {
                        perror("waitpid");
                    } else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
                        fprintf(stderr, "Command exited with status %d\n",
                                WEXITSTATUS(status));
                    } else if (WIFSIGNALED(status)) {
                        fprintf(stderr, "Command terminated by signal %d\n",
                                WTERMSIG(status));
                    }
                }
            }
        }
    }

    return 0;
}

/* PLACE SIGNAL CODE HERE */
