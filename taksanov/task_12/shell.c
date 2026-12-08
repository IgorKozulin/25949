#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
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

    /* PLACE SIGNAL CODE HERE */

    snprintf(prompt, sizeof(prompt), "[%s] ", argv[0]);

    while (promptline(prompt, line, sizeof(line)) > 0) {    /* until eof */
        if ((ncmds = parseline(line)) <= 0)
            continue;   /* read next line */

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

            /* FORK AND EXECUTE */

        }

    } /* close while */

    return 0;
}

/* PLACE SIGNAL CODE HERE */
