#include <pwd.h>
#include <stdio.h>
#include "pwd_query_shim.h"

// 有效的原生静态记录重用；当前 refcount 快照与此行为尚不一致。
int main(void) {
    struct passwd *first = getpwuid(PWD_TEST_USER);
    if (!first) return 1;
    char *old_name = first->pw_name;
    struct passwd *second = getpwuid(PWD_TEST_LAYOUT);
    if (!second) return 2;
    printf("static:%d:%d:%c\n", first == second, old_name == second->pw_name,
           first->pw_name[0]);
    return 0;
}
