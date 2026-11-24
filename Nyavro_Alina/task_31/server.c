#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>

#define SOCKET_PATH "./socket"   // путь к файлу сокета (адрес сервера в ФС)
#define MAX_CLIENTS 100          // максимум одновременно обслуживаемых клиентов
#define BUF_SIZE 4096            // размер буфера для чтения от клиента

/* Флаг завершения программы.
   Меняется из обработчика сигнала, поэтому тип - volatile sig_atomic_t. */
static volatile sig_atomic_t keep_running = 1;

/* Обработчик SIGINT/SIGTERM.
   Только ставит флаг */
static void handle_sigint(int sig) {
    (void)sig;
    keep_running = 0;
}

static void write_all(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;   // прерывание сигналом - повторяем
            return;                         // stdout может быть закрыт - просто выходим
        }
        off += (size_t)n;
    }
}

int main(void) {
    int server_fd; // слушающий сокет
    struct sockaddr_un addr;   // адрес сокета (путь в ФС)
    struct pollfd fds[MAX_CLIENTS + 1];  // массив для poll
    int nfds = 1;  // сколько элементов fds реально проверять
    int clients_count = 0;    // сколько клиентов сейчас подключено
    unsigned char buf[BUF_SIZE];  // буфер для чтения от клиента

    // ---- Установка обработчиков сигналов ----
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // ---- Подготовка: unlink старого файла сокета, socket, bind, listen ----
    /* unlink(SOCKET_PATH) перед bind() обязателен, иначе при повторном
       запуске bind вернёт "Address already in use". */
    unlink(SOCKET_PATH);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); exit(EXIT_FAILURE); }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); close(server_fd); exit(EXIT_FAILURE);
    }
    if (listen(server_fd, 5) < 0) {
        perror("listen"); close(server_fd); unlink(SOCKET_PATH); exit(EXIT_FAILURE);
    }

    // ---- Инициализация массива poll ----
    /* fds[0] - слушающий сокет; остальные слоты помечаем fd = -1
       (маркер свободного слота). poll игнорирует элементы с fd < 0. */
    for (int i = 0; i <= MAX_CLIENTS; ++i) {
        fds[i].fd      = -1;
        fds[i].events  = 0;
        fds[i].revents = 0;
    }
    fds[0].fd     = server_fd;
    fds[0].events = POLLIN;

    printf("[СЕРВЕР] Запущен. Ожидание подключений на %s...\n", SOCKET_PATH);
    printf("[СЕРВЕР] Нажмите Ctrl+C для остановки.\n");
    fflush(stdout);

    // ---- Главный цикл мультиплексирования ----
    while (keep_running) {
        /* Таймаут 1000 мс нужен для периодической проверки флага
           завершения программы (по Ctrl+C). */
        int ready = poll(fds, (nfds_t)nfds, 1000);

        if (ready < 0) {
            if (errno == EINTR) continue;   // прерывание сигналом - не ошибка
            perror("poll");
            break;
        }
        if (ready == 0) continue; // таймаут - проверяем keep_running

        /* Проходим по массиву до nfds. Элементы с fd == -1 пропускаем.
           revents заполняется функцией poll: POLLIN - есть данные для чтения
           (или сокет закрыт клиентом), POLLHUP - соединение разорвано,
           POLLERR - ошибка на дескрипторе. */
        for (int i = 0; i < nfds; ++i) {
            if (fds[i].fd == -1) continue;

            if (fds[i].revents & POLLIN) {
                if (fds[i].fd == server_fd) {
                    // ---- Слушающий сокет: новое подключение ----
                    /* accept возвращает новый дескриптор для общения
                       с конкретным клиентом. Ищем первый свободный слот,
                       записываем туда client_fd, ставим events = POLLIN.
                       Если слот за пределами nfds - увеличиваем nfds. */
                    int client_fd = accept(server_fd, NULL, NULL);
                    if (client_fd < 0) {
                        if (errno != EINTR) perror("accept");
                        continue;
                    }

                    int slot = -1;
                    for (int j = 1; j <= MAX_CLIENTS; ++j) {
                        if (fds[j].fd == -1) { slot = j; break; }
                    }
                    if (slot == -1) {
                        fprintf(stderr, "[СЕРВЕР] Слишком много клиентов, отклоняем fd=%d\n", client_fd);
                        close(client_fd);
                        continue;
                    }

                    fds[slot].fd      = client_fd;
                    fds[slot].events  = POLLIN;
                    fds[slot].revents = 0;
                    clients_count++;
                    if (slot >= nfds) nfds = slot + 1;

                    printf("[СЕРВЕР] Новый клиент подключен (fd=%d). Всего: %d\n",
                           client_fd, clients_count);
                    fflush(stdout);

                } else {
                    // ---- Клиентский сокет: пришли данные ----
                    /* bytes_read > 0: преобразуем буфер в верхний регистр
                       (toupper) и выводим на экран.
                       bytes_read == 0 (EOF): клиент закрыл соединение -
                       немедленно закрываем дескриптор и удаляем из массива,
                       иначе poll будет постоянно сигнализировать о готовности
                       (busy loop).
                       Ошибка (кроме EINTR): то же, что EOF. */
                    ssize_t n = read(fds[i].fd, buf, sizeof(buf));

                    if (n < 0) {
                        if (errno == EINTR) continue;
                        perror("read");
                        close(fds[i].fd);
                        fds[i].fd      = -1;
                        fds[i].events  = 0;
                        clients_count--;
                        printf("[СЕРВЕР] Клиент отключился (ошибка). Осталось клиентов: %d\n",
                               clients_count);
                        fflush(stdout);
                    } else if (n == 0) {
                        int fd = fds[i].fd;
                        close(fd);
                        fds[i].fd      = -1;
                        fds[i].events  = 0;
                        clients_count--;
                        printf("[СЕРВЕР] Клиент %d отключился.\n", fd);
                        printf("[СЕРВЕР] Осталось клиентов: %d\n", clients_count);
                        fflush(stdout);
                    } else {
                        for (ssize_t k = 0; k < n; ++k)
                            buf[k] = (unsigned char)toupper(buf[k]);   // приведение обязательно
                        write_all(STDOUT_FILENO, buf, (size_t)n);
                    }
                }
            }

            // ---- POLLHUP / POLLERR: соединение разорвано или ошибка ----
            /* Обрабатываем как отключение клиента: закрываем дескриптор
               и освобождаем слот. Слушающий сокет сюда не должен попадать;
               fd != -1 - защита, если слот уже освободили в блоке read выше. */
            if (fds[i].revents & (POLLERR | POLLHUP)) {
                if (fds[i].fd != server_fd && fds[i].fd != -1) {
                    int fd = fds[i].fd;
                    close(fd);
                    fds[i].fd      = -1;
                    fds[i].events  = 0;
                    clients_count--;
                    printf("[СЕРВЕР] Клиент %d отключился (HUP/ERR).\n", fd);
                    printf("[СЕРВЕР] Осталось клиентов: %d\n", clients_count);
                    fflush(stdout);
                }
            }
        }

        /* Оптимизация nfds: сдвигаем границу влево, если последние
           слоты пусты. Минимум - 1 (слушающий сокет). */
        while (nfds > 1 && fds[nfds - 1].fd == -1) nfds--;
    }

    // ---- Завершение: закрыть все активные сокеты, unlink файла сокета ----
    printf("\n[СЕРВЕР] Завершение работы...\n");
    for (int i = 0; i < nfds; ++i) {
        if (fds[i].fd != -1) close(fds[i].fd);
    }
    unlink(SOCKET_PATH);
    return 0;
}