#include <sys/socket.h>
#include <string.h>
#include <errno.h>

static int output(int fd, struct sockaddr *address, socklen_t *length) {
    if (!address || !length || *length != 160) { errno = EPROTO; return -3; }
    socklen_t returned = fd == 23 ? 193 : fd == 24 ? 1 : fd == 25 ? 0 : 3;
    size_t written = fd == 26 ? 2 : returned < *length ? returned : *length;
    unsigned char *bytes = (unsigned char *)address;
    for (size_t i = 0; i < written; ++i) bytes[i] = (unsigned char)(i * 3 + 7);
    *length = returned;
    errno = fd == 26 ? EXDEV : ENOSPC;
    return fd == 26 ? -7 : 0;
}
int __wrap_getsockname(int fd, struct sockaddr *address, socklen_t *length) {
    return output(fd, address, length);
}
int __wrap_getpeername(int fd, struct sockaddr *address, socklen_t *length) {
    return output(fd, address, length);
}
ssize_t __wrap_recvfrom(int fd, void *data, size_t count, int flags, struct sockaddr *address, socklen_t *length) {
    if (count != 4 || !data || flags != MSG_PEEK) { errno = EPROTO; return -3; }
    ((unsigned char *)data)[0] = 0x3c;
    int result = output(fd, address, length);
    return result < 0 ? result : 1;
}
