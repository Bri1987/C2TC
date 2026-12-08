#include <poll.h>
#include <errno.h>

int __wrap_poll(struct pollfd *items, nfds_t count, int timeout) {
    if (count != 2 || items[0].fd != -1 || items[1].events != POLLIN) {
        errno = EINVAL;
        return -1;
    }
    if (timeout == -77) { items[0].revents = POLLHUP; errno = EIO; return -1; }
    if (timeout == -78) { errno = EINTR; return -1; }
    items[0].revents = 0; items[1].revents = 0;
    errno = E2BIG;
    return 0;
}
