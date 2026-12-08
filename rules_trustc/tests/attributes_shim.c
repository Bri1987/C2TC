#define _GNU_SOURCE
#include "attributes_shim.h"
#include <sys/xattr.h>
#include <unistd.h>
#include <errno.h>
static int add_unknown;
static struct termios snapshot;
static int last_action;
static int close_source = -1;
static int xattr_fd = -1;
int __real_tcgetattr(int, struct termios *);
int __real_tcsetattr(int, int, const struct termios *);
int __real_fsetxattr(int, const char *, const void *, size_t, int);
void c2tc_test_close_source(int logical);
void c2tc_test_terminal_unknown(int enabled) { add_unknown = enabled; }
const struct termios *c2tc_test_terminal_snapshot(void) { return &snapshot; }
int c2tc_test_terminal_action(void) { return last_action; }
void c2tc_test_xattr_close_source(int logical) { close_source = logical; }
int c2tc_test_xattr_fd(void) { return xattr_fd; }
int __wrap_tcgetattr(int fd, struct termios *value) {
    int result = __real_tcgetattr(fd, value);
    if (result == 0 && add_unknown) {
        value->c_iflag |= IUCLC; value->c_oflag |= OFILL;
        value->c_cflag |= 0x20000000U; value->c_lflag |= XCASE;
    }
    return result;
}
int __wrap_tcsetattr(int fd, int action, const struct termios *value) {
    snapshot = *value; last_action = action;
    return __real_tcsetattr(fd, action, value);
}
int __wrap_fsetxattr(int fd, const char *name, const void *value, size_t length, int flags) {
    xattr_fd = fd;
    if (close_source >= 0) {
        int logical = close_source; close_source = -1; c2tc_test_close_source(logical);
    }
    return __real_fsetxattr(fd, name, value, length, flags);
}
