#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef int (*Printer)(const char *, ...);
typedef int (*Formatter)(char *, size_t, const char *, ...);
static int user_printer(const char *unused, ...) {
    (void)unused;
    va_list args;
    va_start(args, unused);
    int first = va_arg(args, int), second = va_arg(args, int);
    va_end(args);
    return first + second;
}
static Printer choose(int library) { return library ? printf : user_printer; }
static Printer callee_once(Printer value, int *calls) { ++*calls; return value; }
int main(void) {
    Formatter format = &snprintf;
    char output[32];
    if (format(output, sizeof output, "%s:%d:%.1f", "ok", 7, 2.5) != 8 ||
        strcmp(output, "ok:7:2.5")) return 1;
    if ((*format)(output, 4, "%d:%s", 42, "ok") != 5 || strcmp(output, "42:")) return 2;
    if (format(output, sizeof output, "%%") != 1 || strcmp(output, "%")) return 3;
    void *erased = (void *)format;
    Formatter restored = (Formatter)erased;
    if (restored != format || restored(output, sizeof output, "%d", 12) != 2 ||
        strcmp(output, "12")) return 4;
    Printer library = choose(1), user = choose(0);
    if (library != printf || user != user_printer || user("", 4, 5) != 9) return 5;
    int calls = 0;
    if (callee_once(library, &calls)("%s:%d\n", "indirect", 3) != 11 || calls != 1) return 6;
    if (library("plain\n") != 6) return 7;
    int (*to_stream)(FILE *, const char *, ...) = fprintf;
    if (to_stream(stderr, "%s:%d\n", "stream", 2) != 9) return 8;
    return 0;
}
