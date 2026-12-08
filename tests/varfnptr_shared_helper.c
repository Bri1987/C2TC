#include <stdarg.h>
#include <stdio.h>

static int double_argument(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int argument = va_arg(args, int);
    va_end(args);
    return argument * 2;
}

int (*shared_printer(int native))(const char *, ...) {
    return native ? &printf : &double_argument;
}
