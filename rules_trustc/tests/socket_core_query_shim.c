#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>

static int shape_ok(int fd, const void *data, size_t count) {
    int shape = fd % 10;
    return (fd / 10 == 30 || fd / 10 == 31) && errno == 73 &&
        (!!data == !!shape) && count == (shape == 2 ? 4u : 0u);
}
static int finish(int fd, int ok) {
    errno = ok ? (fd >= 310 ? EXDEV : ENOSPC) : EPROTO;
    return !ok || fd >= 310 ? -1 : 0;
}
static ssize_t input(int fd, const void *data, size_t count) {
    int ok = shape_ok(fd, data, count);
    const unsigned char *bytes = data;
    for (size_t i = 0; ok && i < count; ++i) ok = bytes[i] == (unsigned char)(0x30 + i);
    return finish(fd, ok) < 0 ? -1 : (ssize_t)count;
}
static ssize_t output(int fd, void *data, size_t count) {
    int ok = shape_ok(fd, data, count);
    if (ok && count) { ((unsigned char *)data)[0] = 0x50; ((unsigned char *)data)[1] = 0x51; }
    return finish(fd, ok) < 0 ? -1 : count ? 2 : 0;
}
int __wrap_socket(int domain, int type, int protocol) {
    int fd = domain == 900 ? 300 : domain == 901 ? 310 : -1;
    int ok = fd >= 0 && errno == 73 && type == 0x40000001 && protocol == -9;
    return finish(fd, ok) < 0 ? -1 : 41;
}
int __wrap_socketpair(int domain, int type, int protocol, int pair[2]) {
    int fd = domain == 900 ? 300 : domain == 901 ? 310 : -1;
    int ok = fd >= 0 && errno == 73 && type == 0x40000001 && protocol == -9;
    if (ok && fd == 300) { pair[0] = 41; pair[1] = 42; }
    return finish(fd, ok);
}
int __wrap_listen(int fd, int backlog) { return finish(fd, errno == 73 && backlog == -123); }
int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length) {
    return input(fd, address, length) < 0 ? -1 : 0;
}
int __wrap_connect(int fd, const struct sockaddr *address, socklen_t length) {
    return input(fd, address, length) < 0 ? -1 : 0;
}
ssize_t __wrap_send(int fd, const void *data, size_t count, int flags) {
    if (flags != 0x40001000) { errno = EPROTO; return -1; }
    return input(fd, data, count);
}
ssize_t __wrap_recv(int fd, void *data, size_t count, int flags) {
    if (flags != 0x40001000) { errno = EPROTO; return -1; }
    return output(fd, data, count);
}
ssize_t __wrap_sendto(int fd, const void *data, size_t count, int flags, const struct sockaddr *address, socklen_t length) {
    if (address || length) { errno = EPROTO; return -1; }
    return __wrap_send(fd, data, count, flags);
}
ssize_t __wrap_recvfrom(int fd, void *data, size_t count, int flags, struct sockaddr *address, socklen_t *length) {
    if (address || length) { errno = EPROTO; return -1; }
    return __wrap_recv(fd, data, count, flags);
}
ssize_t __wrap_read(int fd, void *data, size_t count) { return output(fd, data, count); }
ssize_t __wrap_write(int fd, const void *data, size_t count) { return input(fd, data, count); }
int __wrap_setsockopt(int fd, int level, int option, const void *data, socklen_t length) {
    if (level != -7 || option != -8) { errno = EPROTO; return -1; }
    return input(fd, data, length) < 0 ? -1 : 0;
}
int __wrap_getsockopt(int fd, int level, int option, void *data, socklen_t *length) {
    if (level != -7 || option != -8 || !length) { errno = EPROTO; return -1; }
    ssize_t result = output(fd, data, *length);
    if (result >= 0) *length = (socklen_t)result;
    return result < 0 ? -1 : 0;
}
