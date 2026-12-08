#include <sys/xattr.h>
#include <errno.h>
#include <stdio.h>

/* Link with xattr_query_shim.c for deterministic raw bytes/flags/errno. */
int main(void) {
    unsigned char data[3] = {255, 0, 127};
    errno = 71;
    int result = fsetxattr(23, "user.cpp2trustc", data, sizeof(data), 0x40000000);
    printf("success:%d:%d:%d:%d\n", result, errno, data[0], data[2]);
    errno = 72;
    result = fsetxattr(23, "user.cpp2trustc", data, sizeof(data), XATTR_CREATE);
    printf("failure:%d:%d\n", result, errno);
    return 0;
}
