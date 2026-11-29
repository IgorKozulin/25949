#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>

#include "shell.h"

// Глобальные переменные, которые используются парсером и shell.
char *infile, *outfile, *appfile;
struct command cmds[MAXCMDS];
char bkgrnd;

/*
 * Перенаправляет стандартный файловый дескриптор на указанный файл.
 * Например, STDIN_FILENO для перенаправления ввода или
 * STDOUT_FILENO для перенаправления вывода.
 */
static void redirect_fd(const char *filename, int flags, int target_fd)
{
    int fd;
    int new_fd;

    // Открываем файл в нужном режиме.
    fd = open(filename, flags, 0666);

    if (fd == -1)
    {
        perror(filename);
        _exit(1);
    }

    // Закрываем стандартный дескриптор, чтобы освободить его номер.
    if (close(target_fd) == -1)
    {
        perror("close");
        close(fd);
        _exit(1);
    }

    /*
     * dup() создаёт копию дескриптора fd с минимальным свободным номером.
     * Поскольку target_fd только что закрыли, dup() должен вернуть именно его.
     */
    new_fd = dup(fd);

    if (new_fd == -1)
    {
        perror("dup");
        close(fd);
        _exit(1);
    }

    // Проверяем, что файл действительно подключён к нужному стандартному потоку.
    if (new_fd != target_fd)
    {
        fprintf(stderr, "dup: unexpected file descriptor\n");
        close(new_fd);
        close(fd);
        _exit(1);
    }

    close(fd);
}

int main(int argc, char *argv[])
{
    int i;
    int ncmds;
    int status;

    pid_t pid;

    char line[1024];
    char prompt[50];

    (void)argc;

    // Формируем приглашение shell с именем программы.
    snprintf(prompt, sizeof(prompt), "[%s] ", argv[0]);

    // Читаем команды до конца входного потока (EOF).
    while (promptline(prompt, line, sizeof(line)) > 0)
    {
        // Разбираем строку и получаем количество команд.
        ncmds = parseline(line);

        // Если команда не введена или парсер обнаружил ошибку, переходим к следующему вводу.
        if (ncmds <= 0)
            continue;

        /*
         * Запускаем каждую команду в отдельном дочернем процессе.
         * fork() создаёт копию текущего процесса.
         */
        for (i = 0; i < ncmds; i++)
        {
            // Пропускаем пустые команды.
            if (cmds[i].cmdargs[0] == NULL)
                continue;

            // Создаём дочерний процесс.
            pid = fork();

            if (pid == -1)
            {
                perror("fork");
                continue;
            }

            // В дочернем процессе fork() возвращает 0.
            if (pid == 0)
            {
                /*
                 * Перенаправляем ввод первой команды.
                 * После этого программа будет читать данные из файла,
                 * а не из стандартного ввода.
                 */
                if (i == 0 && infile != NULL)
                {
                    redirect_fd(
                        infile,
                        O_RDONLY,
                        STDIN_FILENO);
                }

                /*
                 * Перенаправляем вывод последней команды.
                 * Остальные команды используют стандартный вывод.
                 */
                if (i == ncmds - 1)
                {
                    if (outfile != NULL)
                    {
                        // Открываем файл для записи, предварительно очищая его содержимое.
                        redirect_fd(
                            outfile,
                            O_WRONLY | O_CREAT | O_TRUNC,
                            STDOUT_FILENO);
                    }
                    else if (appfile != NULL)
                    {
                        // Открываем файл для записи, добавляя данные в его конец.
                        redirect_fd(
                            appfile,
                            O_WRONLY | O_CREAT | O_APPEND,
                            STDOUT_FILENO);
                    }
                }

                /*
                 * Заменяем текущий процесс указанной программой.
                 * cmdargs[0] содержит имя программы,
                 * а cmdargs — её аргументы.
                 */
                execvp(
                    cmds[i].cmdargs[0],
                    cmds[i].cmdargs);

                /*
                 * Если execvp завершился успешно, выполнение сюда не вернётся.
                 * Если вернулся — значит, запустить программу не удалось.
                 */
                perror(cmds[i].cmdargs[0]);
                _exit(127);
            }

            // Здесь выполняется родительский процесс.

            if (bkgrnd)
            {
                /*
                 * Фоновый режим:
                 * родитель не ожидает завершения дочернего процесса
                 * и сразу продолжает работу shell.
                 */
                printf("background process PID: %ld\n", (long)pid);
                fflush(stdout);
            }
            else
            {
                /*
                 * Обычный режим:
                 * waitpid() ожидает завершения конкретного дочернего процесса.
                 * Если ожидание прервано сигналом (EINTR), повторяем вызов.
                 */
                while (waitpid(pid, &status, 0) == -1)
                {
                    if (errno == EINTR)
                        continue;

                    perror("waitpid");
                    break;
                }
            }
        }
    }

    return 0;
}