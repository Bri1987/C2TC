#include <sys/xattr.h>
#include <errno.h>
#include <stdio.h>

int main(void) {
    int (*set_attribute)(int, const char *, const void *, size_t, int) = fsetxattr;
    errno = 73;
    int result = set_attribute(-1, "user.cpp2trustc-zero", NULL, 0, 0);
    printf("zero:%d:%d\n", result, errno);
    return result == -1 && errno == EBADF ? 0 : 1;
}
