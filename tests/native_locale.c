#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>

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
    if (change(LC_ALL, "C") == NULL) return 1;
    struct lconv *fields = localeconv();
    struct lconv snapshot = *fields;
    printf("numeric=%s separator=%s digits=%d\n",
           fields->decimal_point, fields->thousands_sep, fields->frac_digits);
    if (strcmp(snapshot.decimal_point, ".") != 0 ||
        snapshot.mon_grouping[0] != '\0' ||
        snapshot.int_n_sign_posn != fields->int_n_sign_posn)
        return 2;
    return 0;
}
