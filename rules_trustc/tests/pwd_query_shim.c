#define _GNU_SOURCE
#include "pwd_query_shim.h"
#include <pwd.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
static int calls;
int c2tc_test_pwd_calls(void) { return calls; }
void c2tc_test_pwd_reset(void) { calls = 0; }
int __real_getpwuid_r(uid_t, struct passwd *, char *, size_t, struct passwd **);
struct passwd *__real_getpwuid(uid_t);
int __wrap_getpwuid_r(uid_t uid, struct passwd *pw, char *buffer, size_t capacity, struct passwd **result) {
    ++calls;
    if (uid < PWD_TEST_USER || uid > PWD_TEST_SUCCESS_ERRNO)
        return __real_getpwuid_r(uid, pw, buffer, capacity, result);
    *result = NULL;
    if (uid == PWD_TEST_MISSING) { errno = EACCES; return 0; }
    if (uid == PWD_TEST_LIMIT) { errno = ERANGE; return ERANGE; }
    if (uid == PWD_TEST_ZERO_ERROR) { errno = 0; return EIO; }
    if (uid == PWD_TEST_ERROR) { errno = EACCES; return EIO; }
    if (uid == PWD_TEST_PARTIAL_ERROR) {
        if (capacity > 4) buffer[4] = 'P';
        errno = ENETUNREACH; return EIO;
    }
    memset(pw, 0, sizeof(*pw)); pw->pw_uid = 37; pw->pw_gid = 41;
    if (uid == PWD_TEST_NULL_FIELDS) { *result = pw; return 0; }
    if (uid == PWD_TEST_LAYOUT || uid == PWD_TEST_BAD_FIELD) {
        if (capacity < 24) return ERANGE;
        memcpy(buffer + 5, "hi", 3); memcpy(buffer + 13, "/", 2);
        pw->pw_name = uid == PWD_TEST_BAD_FIELD ? (char *)"outside" : buffer + 5;
        pw->pw_passwd = pw->pw_name; pw->pw_dir = buffer + 13; pw->pw_shell = pw->pw_dir;
        *result = pw; return 0;
    }
    size_t name_length = uid == PWD_TEST_LARGE ? 70000 : 2;
    size_t needed = name_length + 1 + 3 + 3 + 4 + 3;
    if (capacity < needed) { errno = ERANGE; return ERANGE; }
    size_t offset = 0;
    pw->pw_name = buffer;
    if (uid == PWD_TEST_LARGE) memset(buffer, 'L', name_length);
    else { buffer[0] = 'a'; buffer[1] = (char)0xff; }
    buffer[name_length] = 0; offset = name_length + 1;
    pw->pw_passwd = buffer + offset; memcpy(buffer + offset, "p\377", 3); offset += 3;
    pw->pw_gecos = buffer + offset; memcpy(buffer + offset, "G\377", 3); offset += 3;
    pw->pw_dir = buffer + offset; memcpy(buffer + offset, "/h\377", 4); offset += 4;
    pw->pw_shell = buffer + offset; memcpy(buffer + offset, "/s", 3);
    if (uid == PWD_TEST_SUCCESS_ERRNO) errno = E2BIG;
    *result = pw; return 0;
}
struct passwd *__wrap_getpwuid(uid_t uid) {
    if (uid < PWD_TEST_USER || uid > PWD_TEST_SUCCESS_ERRNO) return __real_getpwuid(uid);
    static struct passwd value; static char storage[75032]; struct passwd *result = NULL;
    if (__wrap_getpwuid_r(uid, &value, storage, sizeof(storage), &result) != 0) return NULL;
    return result;
}
