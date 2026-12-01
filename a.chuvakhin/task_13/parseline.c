#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "shell.h"

int parseline(char *line)
{
    const char delimiters[] = " \t\r\n\v\f|&<>;";
    int ncmds = 0;
    int nargs = 0;
    char *s = line;

    bkgrnd = 0;
    infile = outfile = appfile = NULL;
    for (int i = 0; i < MAXCMDS; ++i) {
        cmds[i].cmdargs[0] = NULL;
        cmds[i].cmdflag = 0;
    }

    char symbol = *s;
    while (symbol != '\0') {
        if (isspace((unsigned char)symbol)) {
            symbol = *++s;
            continue;
        }

        char **word = NULL;
        switch (symbol) {
        case '&':
            bkgrnd = 1;
            break;
        case '|':
        case ';':
            if (nargs == 0 || (symbol == '|' && ncmds == MAXCMDS - 1)) {
                goto syntax_error;
            }
            if (symbol == '|') {
                cmds[ncmds].cmdflag |= OUTPIP;
                cmds[ncmds + 1].cmdflag |= INPIP;
            }
            ++ncmds;
            nargs = 0;
            break;
        case '<':
        case '>':
            word = symbol == '<' ? &infile : &outfile;
            ++s;
            if (symbol == '>' && *s == '>') {
                word = &appfile;
                ++s;
            }
            s += strspn(s, " \t\r\n\v\f");
            if (strchr(delimiters, *s) != NULL) {
                goto syntax_error;
            }
            break;
        default:
            if (ncmds == MAXCMDS || nargs == MAXARGS - 1) {
                goto syntax_error;
            }
            word = &cmds[ncmds].cmdargs[nargs++];
            cmds[ncmds].cmdargs[nargs] = NULL;
            break;
        }

        if (word != NULL) {
            *word = s;
            s += strcspn(s, delimiters);
            /* Remember the separator before terminating the word. */
            symbol = *s;
            *s = '\0';
        } else {
            symbol = *++s;
        }
    }

    if (nargs == 0 && ncmds > 0 && (cmds[ncmds - 1].cmdflag & OUTPIP)) {
        goto syntax_error;
    }
    return ncmds + (nargs > 0);

syntax_error:
    fputs("syntax error\n", stderr);
    return -1;
}
