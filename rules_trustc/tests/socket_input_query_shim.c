#include <sys/socket.h>
#include <errno.h>

static int address_ok(int fd, const struct sockaddr *address, socklen_t length) {
    if (fd != 41 || !address || length != 160) return 0;
    const unsigned char *bytes = (const unsigned char *)address;
    for (unsigned i = 0; i < length; ++i) if (bytes[i] != (unsigned char)(i + 19)) return 0;
    return 1;
}
int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length) {
    errno = address_ok(fd, address, length) ? EXDEV : EINVAL; return -7;
}
int __wrap_connect(int fd, const struct sockaddr *address, socklen_t length) {
    errno = address_ok(fd, address, length) ? EXDEV : EINVAL; return -7;
}
ssize_t __wrap_sendto(int fd, const void *data, size_t count, int flags,
    const struct sockaddr *address, socklen_t length) {
    int destination_ok = fd == 42 ? address && length == 0 : address_ok(fd, address, length);
    int ok = destination_ok && count == 10 && flags == 37;
    const unsigned char *bytes = data;
    if (!bytes) ok = 0;
    else for (unsigned i = 0; i < count; ++i) if (bytes[i] != (unsigned char)(i + 23)) ok = 0;
    errno = ok ? EXDEV : EINVAL; return -7;
}
