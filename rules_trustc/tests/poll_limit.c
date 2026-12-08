#include <poll.h>
#include <errno.h>
#include <stdio.h>

/* The runner sets RLIMIT_NOFILE to 16; no extra API needs a translation rule. */
int main(void) {
    struct pollfd items[17];
    for (int i = 0; i < 17; ++i) {
        items[i].fd = -1; items[i].events = 0; items[i].revents = 83;
    }
    errno = 37;
    int result = poll(items, 17, 0);
    printf("limit:%d:%d:%d:%d\n", result, errno, items[0].revents, items[16].revents);
    return result == -1 && errno == EINVAL && items[0].revents == 83 && items[16].revents == 83 ? 0 : 1;
}
