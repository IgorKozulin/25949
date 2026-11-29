#include <stdio.h>
#include <ctype.h>
#include <string.h>

#include "shell.h"

static char *blankskip(register char *);

static char *wordend(char *s, const char *delim)
{
    char *end = strpbrk(s, delim);

    if (end == NULL)
        return s + strlen(s);

    if (isspace((unsigned char)*end))
    {
        *end = '\0';
        return end + 1;
    }

    return end;
}

int parseline(char *line)
{
    int nargs, ncmds;
    register char *s;
    char aflg = 0;
    int rval;
    register int i;
    static char delim[] = " \t|&<>;\n";

    // Сбрасываем состояние перед разбором новой строки.
    bkgrnd = nargs = ncmds = rval = 0;
    s = line;
    infile = outfile = appfile = (char *)NULL;

    for (i = 0; i < MAXCMDS; i++)
    {
        cmds[i].cmdflag = 0;
        cmds[i].cmdargs[0] = NULL;
    }

    while (*s)
    {
        s = blankskip(s);
        if (!*s)
            break;

        // Обрабатываем специальные символы shell.
        switch (*s)
        {
        case '&':
            ++bkgrnd;
            *s++ = '\0';
            break;

        case '>':
            aflg = 0;
            if (*(s + 1) == '>')
            {
                ++aflg;
                *s++ = '\0';
            }
            *s++ = '\0';
            s = blankskip(s);

            if (!*s)
            {
                fprintf(stderr, "syntax error\n");
                return (-1);
            }

            // Сохраняем имя файла для перезаписи или добавления в конец.
            if (aflg)
                appfile = s;
            else
                outfile = s;

            aflg = 0;
            s = wordend(s, delim);
            break;

        case '<':
            *s++ = '\0';
            s = blankskip(s);

            if (!*s)
            {
                fprintf(stderr, "syntax error\n");
                return (-1);
            }

            infile = s;
            s = wordend(s, delim);
            break;

        case '|':
            if (nargs == 0)
            {
                fprintf(stderr, "syntax error\n");
                return (-1);
            }

            // Отмечаем соединение текущей команды со следующей через pipe.
            cmds[ncmds++].cmdflag |= OUTPIP;
            cmds[ncmds].cmdflag |= INPIP;
            *s++ = '\0';
            nargs = 0;
            break;

        case ';':
            *s++ = '\0';
            ++ncmds;
            nargs = 0;
            break;

        default:
            // Добавляем аргумент к текущей команде.
            if (nargs == 0)
                rval = ncmds + 1;

            cmds[ncmds].cmdargs[nargs++] = s;
            cmds[ncmds].cmdargs[nargs] = (char *)NULL;
            s = wordend(s, delim);
            break;
        }
    }

    // Проверяем, что после символа pipe указана команда.
    if (ncmds > 0 && (cmds[ncmds - 1].cmdflag & OUTPIP))
    {
        if (nargs == 0)
        {
            fprintf(stderr, "syntax error\n");
            return (-1);
        }
    }

    return (rval);
}

static char *blankskip(register char *s)
{
    while (*s && isspace((unsigned char)*s))
        ++s;

    return s;
}
