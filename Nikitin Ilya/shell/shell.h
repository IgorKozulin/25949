#define MAXARGS 256 // Максимальное количество аргументов одной команды.
#define MAXCMDS 50  // Максимальное количество команд в одной строке.

struct command
{
    char *cmdargs[MAXARGS];
    char cmdflag;
};

/* Флаги для обозначения соединения команд через pipe. */
#define OUTPIP 01 // Команда передаёт вывод следующей команде.
#define INPIP 02  // Команда получает ввод от предыдущей команды.

extern struct command cmds[];

extern char *infile, *outfile, *appfile;
extern char bkgrnd;

// Функции разбора команды и чтения строки из ввода.
int parseline(char *);
int promptline(char *, char *, int);