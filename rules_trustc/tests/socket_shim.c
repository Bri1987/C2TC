#define _GNU_SOURCE
#include <sys/socket.h>
#include <stddef.h>
static int mode, observed[4];
void socket_test_mode(int value) { mode = value; }
int socket_test_flags(int operation) { return observed[operation]; }
ssize_t __real_send(int, const void *, size_t, int);
ssize_t __real_recv(int, void *, size_t, int);
ssize_t __real_sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t __real_recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
int __real_getsockname(int, struct sockaddr *, socklen_t *);
int __real_getpeername(int, struct sockaddr *, socklen_t *);
int __real_getsockopt(int, int, int, void *, socklen_t *);
ssize_t __wrap_send(int fd, const void *p, size_t n, int flags) {
    observed[0] = flags; return __real_send(fd, p, n, flags);
}
ssize_t __wrap_recv(int fd, void *p, size_t n, int flags) {
    observed[1] = flags; return __real_recv(fd, p, n, flags);
}
ssize_t __wrap_sendto(int fd, const void *p, size_t n, int flags, const struct sockaddr *a, socklen_t len) {
    observed[2] = flags; return __real_sendto(fd, p, n, flags, a, len);
}
ssize_t __wrap_recvfrom(int fd, void *p, size_t n, int flags, struct sockaddr *a, socklen_t *len) {
    observed[3] = flags;
    if (mode == 1 || mode == 2) { if (len) *len = mode == 1 ? 1 : 129; return 0; }
    return __real_recvfrom(fd, p, n, flags, a, len);
}
int __wrap_getsockname(int fd, struct sockaddr *p, socklen_t *len) {
    if (mode == 1 || mode == 2) { *len = mode == 1 ? 1 : 129; return 0; }
    return __real_getsockname(fd, p, len);
}
int __wrap_getpeername(int fd, struct sockaddr *p, socklen_t *len) {
    if (mode == 1 || mode == 2) { *len = mode == 1 ? 1 : 129; return 0; }
    return __real_getpeername(fd, p, len);
}
int __wrap_getsockopt(int fd, int level, int name, void *p, socklen_t *len) {
    if (mode == 3) { *len = 1; return 0; }
    return __real_getsockopt(fd, level, name, p, len);
}
