#include <signal.h>

static sig_t handler;

int main(void) {
    handler(1);
    return 0;
}
