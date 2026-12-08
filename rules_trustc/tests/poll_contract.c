#include <poll.h>
#include <errno.h>
#include <stdio.h>

/* Link with poll_query_shim.c for partial/error writes and success errno. */
int main(void) {
    struct pollfd items[2] = {{-1, 0x4000, 71}, {-2, POLLIN, 72}};
    errno = 31;
    int result = poll(items, 2, -77);
    printf("partial:%d:%d:%d:%d\n", result, errno, items[0].revents, items[1].revents);
    items[0].revents = 81; items[1].revents = 82;
    errno = 32;
    result = poll(items, 2, -78);
    printf("unchanged:%d:%d:%d:%d\n", result, errno, items[0].revents, items[1].revents);
    errno = 33;
    result = poll(items, 2, 0);
    printf("success:%d:%d:%d:%d\n", result, errno, items[0].revents, items[1].revents);
    return 0;
}
