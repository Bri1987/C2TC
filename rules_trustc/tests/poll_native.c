#include <poll.h>
#include <stdio.h>

int main(void) {
    int (*wait_for)(struct pollfd *, nfds_t, int) = poll;
    struct pollfd zero = {0};
    struct pollfd item = {.fd = -1, .events = 0x4000, .revents = 99};
    struct pollfd copy = item;
    item.events = 2;
    int result = wait_for(&copy, 1, 0);
    printf("poll:%d:%d:%d:%d\n", result, copy.revents, copy.events, zero.fd);
    printf("empty:%d\n", wait_for(NULL, 0, 0));
    return 0;
}
