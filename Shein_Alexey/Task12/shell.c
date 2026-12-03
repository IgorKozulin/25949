#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef EXECUTE
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "shell.h"

char *infile, *outfile, *appfile;
struct command cmds[MAXCMDS];
char bkgrnd;

#ifdef DEBUG
static void print_parse(int count)
{
    int i;
    int j;

    for (i = 0; i < count; ++i) {
        for (j = 0; cmds[i].cmdargs[j] != NULL; ++j) {
            fprintf(stderr, "cmd[%d].cmdargs[%d] = %s\n",
                    i, j, cmds[i].cmdargs[j]);
        }
        fprintf(stderr, "cmds[%d].cmdflag = %o\n",
                i, (unsigned int)(unsigned char)cmds[i].cmdflag);
    }
    if (infile != NULL) {
        fprintf(stderr, "infile = %s\n", infile);
    }
    if (outfile != NULL) {
        fprintf(stderr, "outfile = %s\n", outfile);
    }
    if (appfile != NULL) {
        fprintf(stderr, "appfile = %s\n", appfile);
    }
    fprintf(stderr, "bkgrnd = %d\n", (int)bkgrnd);
}
#endif

#ifdef EXECUTE
static void reap_background(void)
{
    int status;

    for (;;) {
        pid_t pid = waitpid(-1, &status, WNOHANG);

        if (pid > 0 || (pid == -1 && errno == EINTR)) {
            continue;
        }
        break;
    }
}

static void execute_commands(int count)
{
    int i;

    if (infile != NULL || outfile != NULL || appfile != NULL) {
        fprintf(stderr, "Redirections belong to Task15\n");
        return;
    }
    for (i = 0; i < count; ++i) {
        if (cmds[i].cmdflag != 0) {
            fprintf(stderr, "Pipelines are not implemented in Task14\n");
            return;
        }
    }

    if (fflush(NULL) == EOF) {
        perror("fflush");
        return;
    }

    for (i = 0; i < count; ++i) {
        pid_t pid = fork();

        if (pid == -1) {
            perror("fork");
            return;
        }
        if (pid == 0) {
            int error;

            execvp(cmds[i].cmdargs[0], cmds[i].cmdargs);
            error = errno;
            perror(cmds[i].cmdargs[0]);
            _exit(error == ENOENT ? 127 : 126);
        }
        if (bkgrnd) {
            printf("[%ld]\n", (long)pid);
            fflush(stdout);
        } else {
            int status;
            pid_t waited;

            do {
                waited = waitpid(pid, &status, 0);
            } while (waited == -1 && errno == EINTR);

            if (waited == -1) {
                perror("waitpid");
            } else if (WIFSIGNALED(status)) {
                fprintf(stderr, "Process %ld terminated by signal %d\n",
                        (long)pid, WTERMSIG(status));
            } else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
                fprintf(stderr, "Process %ld exited with code %d\n",
                        (long)pid, WEXITSTATUS(status));
            }
        }
    }
}
#endif

int main(int argc, char *argv[])
{
    char line[MAXLINE];
    char prompt[128];
    int result = EXIT_SUCCESS;

    (void)argc;
    snprintf(prompt, sizeof(prompt), "[%.100s] ", argv[0]);

    for (;;) {
        int input;
        int count;

#ifdef EXECUTE
        reap_background();
#endif
        input = promptline(prompt, line, sizeof(line));
        if (input == 0) {
            break;
        }
        if (input == -2) {
            continue;
        }
        if (input == -1) {
            perror("promptline");
            result = EXIT_FAILURE;
            break;
        }
        count = parseline(line);
        if (count <= 0) {
            continue;
        }
#ifdef DEBUG
        print_parse(count);
#endif
#ifdef EXECUTE
        execute_commands(count);
#endif
    }
#ifdef EXECUTE
    reap_background();
#endif
    return result;
}
