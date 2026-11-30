#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <termios.h>

static volatile sig_atomic_t beep_count = 0;
static volatile sig_atomic_t got_sigquit = 0;
static volatile sig_atomic_t got_sigalrm = 0;

static struct termios orig_termios;
static int termios_saved = 0;

void restore_termios(void) {
    if (termios_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
    }
}

void disable_ctrl_echo(void) {
    if (!isatty(STDIN_FILENO)) {
        return;
    }
    if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) {
        return;
    }
    termios_saved = 1;
    atexit(restore_termios);

    struct termios raw = orig_termios;
    raw.c_lflag &= ~ECHO;
#ifdef ECHOCTL
    raw.c_lflag &= ~ECHOCTL;
#endif
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

void handle_sigint(int sig) {
    (void)sig;
    beep_count++;
    write(STDOUT_FILENO, "\a", 1);
}

void handle_sigquit(int sig) {
    (void)sig;
    got_sigquit = 1;
}

void handle_sigalrm(int sig) {
    (void)sig;
    got_sigalrm = 1;
}

int main(void) {
    struct sigaction sa_int, sa_quit, sa_alrm;
    sigset_t mask, oldmask;

    disable_ctrl_echo();

    memset(&sa_int, 0, sizeof(sa_int));
    sa_int.sa_handler = handle_sigint;
    sigemptyset(&sa_int.sa_mask);
    if (sigaction(SIGINT, &sa_int, NULL) == -1) {
        perror("sigaction SIGINT");
        return EXIT_FAILURE;
    }

    memset(&sa_quit, 0, sizeof(sa_quit));
    sa_quit.sa_handler = handle_sigquit;
    sigemptyset(&sa_quit.sa_mask);
    if (sigaction(SIGQUIT, &sa_quit, NULL) == -1) {
        perror("sigaction SIGQUIT");
        return EXIT_FAILURE;
    }

    memset(&sa_alrm, 0, sizeof(sa_alrm));
    sa_alrm.sa_handler = handle_sigalrm;
    sigemptyset(&sa_alrm.sa_mask);
    if (sigaction(SIGALRM, &sa_alrm, NULL) == -1) {
        perror("sigaction SIGALRM");
        return EXIT_FAILURE;
    }

    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGQUIT);
    sigaddset(&mask, SIGALRM);
    if (sigprocmask(SIG_BLOCK, &mask, &oldmask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    alarm(5);

    while (!got_sigquit && !got_sigalrm) {
        sigsuspend(&oldmask);
    }

    alarm(0);
    sigprocmask(SIG_SETMASK, &oldmask, NULL);

    if (got_sigalrm) {
        printf("Time is up (5s)! Sounded %d time(s).\n", (int)beep_count);
    } else {
        printf("Sounded %d time(s).\n", (int)beep_count);
    }

    return EXIT_SUCCESS;
}
