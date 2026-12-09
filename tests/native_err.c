#include <err.h>
#include <errno.h>
#include <stddef.h>

int main(int argc, char **argv) {
    (void)argv;
    errno = EACCES;
    if (argc == 1) {
        err(23, "open");
    }
    const char *format = argc > 2 ? NULL : "%s[%d]%cX";
    char filename[] = "input";
    const char *detail = argc > 2 ? NULL : filename;
    err(42, format, detail, 7, 0);
}
