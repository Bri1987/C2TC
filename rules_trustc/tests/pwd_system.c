#include <pwd.h>
#include <stdio.h>

#ifndef PWD_SYSTEM_UID
#error Define PWD_SYSTEM_UID to the Linux test process uid
#endif

int main(void) {
    uid_t uid = PWD_SYSTEM_UID;
    struct passwd value = {0};
    struct passwd *result = NULL;
    char bytes[32768];
    int code = getpwuid_r(uid, &value, bytes, sizeof(bytes), &result);
    if (code || result != &value || !value.pw_name) return 1;
    struct passwd *shared = getpwuid(uid);
    if (!shared || !shared->pw_name) return 2;
    int same_id = value.pw_uid == uid && shared->pw_uid == uid;
    int same_name = value.pw_name[0] == shared->pw_name[0];
    printf("system:%d:%d\n", same_id, same_name);
    return !same_id || !same_name;
}
