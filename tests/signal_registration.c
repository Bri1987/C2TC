#define _XOPEN_SOURCE 500
#include <signal.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t received;
static void on_interrupt(int signo) { received = signo; }

static void on_signal(int signo, siginfo_t *info, void *context) {
    (void)context;
    if (signo != SIGUSR1 || info->si_pid != getpid()) _exit(3);
}

int main(void) {
    if (signal(SIGINT, SIG_IGN) == SIG_ERR) return 7;
    if (raise(SIGINT) != 0) return 5;
    if (SIG_IGN != signal(SIGINT, on_interrupt)) return 8;
    if (SIG_ERR != signal(-1, on_interrupt)) return 9;
    if (signal(SIGINT, on_interrupt) != on_interrupt) return 1;
    struct sigaction action = {0};
    action.sa_sigaction = &on_signal;
    action.sa_flags = SA_SIGINFO;
    if (sigaction(SIGUSR1, &action, 0) != 0) return 2;
    if (raise(SIGUSR1) != 0) return 3;
    memset(&action, 0, sizeof action);
    action.sa_handler = on_interrupt;
    action.sa_flags = 0;
    if (sigaction(SIGUSR1, &action, 0) != 0) return 4;
    if (raise(SIGUSR1) != 0 || received != SIGUSR1) return 6;
    return usleep(1);
}
