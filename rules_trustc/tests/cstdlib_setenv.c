#include <stdlib.h>
#include <errno.h>

int main(void) {
    char name[] = "CPP2TRUSTC_CSTDLIB_RULE_SETENV_6F2A";
    char first[] = "first";
    char second[] = "second";
    char invalid[] = "invalid=name";
    int status = setenv(name, first, 1);
    if (status != 0) return 1;
    char *value = getenv(name);
    if (!value || value[0] != 'f') return 2;
    status = setenv(name, second, 0);
    if (status != 0) return 3;
    value = getenv(name);
    if (!value || value[0] != 'f') return 4;
    status = setenv(name, second, 1);
    if (status != 0) return 5;
    value = getenv(name);
    if (!value || value[0] != 's') return 6;
    errno = 0;
    status = setenv(invalid, second, 1);
    if (status != -1 || errno != EINVAL) return 7;
    return 0;
}
