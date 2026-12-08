#include <pwd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "pwd_query_shim.h"

int main(void) {
    struct passwd value = {0};
    struct passwd *result = NULL;
    char bytes[24];
    memset(bytes, '?', sizeof(bytes));
    int (*lookup)(uid_t, struct passwd *, char *, size_t, struct passwd **) = getpwuid_r;
    errno = 91;
    int code = lookup(PWD_TEST_LAYOUT, &value, bytes, sizeof(bytes), &result);
    if (code || result != &value) return 1;
    value.pw_name[0] = 'H';
    printf("r:%d:%d:%c:%u:%d\n", value.pw_name == bytes + 5,
           value.pw_name == value.pw_passwd, bytes[5], (unsigned)value.pw_uid, errno);
    errno = 91;
    struct passwd *found = getpwuid(PWD_TEST_SUCCESS_ERRNO);
    if (!found) return 2;
    int observed = errno;
    printf("get:%u:%d\n", (unsigned)found->pw_uid, observed);
    return observed != E2BIG;
}
