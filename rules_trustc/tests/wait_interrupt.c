#define _DEFAULT_SOURCE
#include <signal.h>
#include <unistd.h>

static void interrupt_wait(int signal_number) { (void)signal_number; }
int c2tc_wait_arm_interrupt(void) {
    struct sigaction action = {0};
    action.sa_handler = interrupt_wait;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGALRM, &action, NULL) != 0) return -1;
    ualarm(10000, 0);
    return 0;
}
