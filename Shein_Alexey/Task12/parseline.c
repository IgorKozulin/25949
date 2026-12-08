#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "shell.h"

static char *blankskip(char *s)
{
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    return s;
}

static char *word_end(char *s)
{
    char *end = strpbrk(s, " \t|&<>;\n\r\v\f");

    if (end == NULL) {
        return s + strlen(s);
    }
    if (isspace((unsigned char)*end)) {
        *end++ = '\0';
    }
    return end;
}

static int syntax_error(void)
{
    fprintf(stderr, "syntax error\n");
    return -1;
}

int parseline(char *line)
{
    char *s = line;
    int current = 0;
    int nargs = 0;

    memset(cmds, 0, sizeof(cmds));
    infile = outfile = appfile = NULL;
    bkgrnd = 0;

    while (*(s = blankskip(s)) != '\0') {
        if (*s == '<' || *s == '>') {
            char kind = *s;
            char **target;
            int append = kind == '>' && s[1] == '>';

            *s++ = '\0';
            if (append) {
                *s++ = '\0';
            }
            s = blankskip(s);
            if (*s == '\0' || strchr("|&<>;", *s) != NULL) {
                return syntax_error();
            }
            if (kind == '<') {
                if (infile != NULL) {
                    return syntax_error();
                }
                target = &infile;
            } else {
                if (outfile != NULL || appfile != NULL) {
                    return syntax_error();
                }
                target = append ? &appfile : &outfile;
            }
            *target = s;
            s = word_end(s);
        } else if (*s == '&') {
            if (nargs == 0) {
                return syntax_error();
            }
            *s++ = '\0';
            if (*blankskip(s) != '\0') {
                return syntax_error();
            }
            bkgrnd = 1;
            return current + 1;
        } else if (*s == '|' || *s == ';') {
            char separator = *s;

            if (nargs == 0) {
                return syntax_error();
            }
            *s++ = '\0';
            if (separator == ';' && *blankskip(s) == '\0') {
                return current + 1;
            }
            if (current + 1 >= MAXCMDS) {
                return syntax_error();
            }
            if (separator == '|') {
                cmds[current].cmdflag |= OUTPIP;
                cmds[current + 1].cmdflag |= INPIP;
            }
            ++current;
            nargs = 0;
        } else {
            if (nargs >= MAXARGS - 1) {
                return syntax_error();
            }
            cmds[current].cmdargs[nargs++] = s;
            cmds[current].cmdargs[nargs] = NULL;
            s = word_end(s);
        }
    }

    if (nargs == 0) {
        if (current != 0 || infile != NULL || outfile != NULL ||
            appfile != NULL) {
            return syntax_error();
        }
        return 0;
    }
    return current + 1;
}
