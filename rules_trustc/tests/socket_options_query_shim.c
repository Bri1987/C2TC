#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string.h>
#include <errno.h>

int __wrap_setsockopt(int fd, int level, int name, const void *data, socklen_t length) {
    int value = 0;
    if (data && length == sizeof(value)) memcpy(&value, data, sizeof(value));
    if (fd != 23 || level != IPPROTO_TCP || name != TCP_NODELAY || value != -7) {
        errno = EPROTO;
        return -1;
    }
    errno = EAGAIN;
    return 0;
}

int __wrap_getsockopt(int fd, int level, int name, void *data, socklen_t *length) {
    if (fd != 23 || level != SOL_SOCKET || name != SO_ERROR || !data || !length || (*length != 2 && *length != 3)) {
        errno = EPROTO;
        return -1;
    }
    if (*length == 3) {
        ((unsigned char *)data)[1] = 119;
        *length = 2;
        errno = EAGAIN;
        return 0;
    }
    ((unsigned char *)data)[0] = 137;
    *length = 3;
    errno = EINTR;
    return -1;
}
