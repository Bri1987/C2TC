#include <errno.h>
#include <locale.h>
#include <stdio.h>

int main(void) {
    char *(*change)(int, const char *) = setlocale;
    const char *names[] = {"C", "POSIX", "C.UTF-8", "cpp2trustc-no-such-locale", ""};
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        errno = 81;
        char *selected = change(LC_ALL, names[i]);
        if (selected) printf("selected=%s\n", selected);
        else printf("failure=%d\n", errno);
        printf("current=%s\n", change(LC_CTYPE, NULL));
    }
    errno = 81;
    char *invalid = change(-999, NULL);
    if (invalid) printf("invalid=%s\n", invalid);
    else printf("invalid-error=%d\n", errno);
    return change(LC_ALL, "C") == NULL;
}
