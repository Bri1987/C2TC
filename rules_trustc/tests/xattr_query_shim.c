#include <sys/xattr.h>
#include <errno.h>
#include <string.h>

int __wrap_fsetxattr(int fd, const char *name, const void *value, size_t length, int flags) {
    const unsigned char *bytes = value;
    if (fd != 23 || strcmp(name, "user.cpp2trustc") || length != 3 ||
        bytes[0] != 255 || bytes[1] != 0 || bytes[2] != 127) {
        errno = EINVAL; return -1;
    }
    if (flags == 0x40000000) { errno = EAGAIN; return 0; }
    errno = EIO; return -1;
}
