#include <stdarg.h>

static int sum(int count, ...) {
    va_list args;
    va_start(args, count);
    int result = 0;
    for (int i = 0; i < count; ++i) result += va_arg(args, int);
    va_end(args);
    return result;
}
static int mixed(int marker, ...) {
    va_list args, copy;
    va_start(args, marker);
    if (va_arg(args, int) != -3) return 1;
    va_copy(copy, args);
    unsigned int u = va_arg(copy, unsigned int);
    if (u != 0xffffffffu || va_arg(args, unsigned int) != u) return 2;
    if (va_arg(args, long) != -9000000000L) return 3;
    if (va_arg(args, unsigned long long) != 0xfedcba9876543210ULL) return 4;
    if (va_arg(args, double) != 2.5 || va_arg(args, int) != 1) return 5;
    va_end(copy);
    va_end(args);
    va_start(args, marker);
    int first = va_arg(args, int);
    va_end(args);
    return first != -3;
}
static int no_values(int tag, ...) {
    va_list args;
    va_start(args, tag);
    va_end(args);
    return tag;
}
static int addressed_tag(int tag, ...) {
    int *alias = &tag;
    va_list args;
    va_start(args, tag);
    *alias += va_arg(args, int);
    va_end(args);
    return tag;
}
typedef int (*ReadFormat)(const char *, ...) __attribute__((format(printf, 1, 2)));

static int read_integer(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int value = va_arg(args, int);
    va_end(args);
    return format[0] == '%' ? value : -1;
}

int main(void) {
    ReadFormat read = read_integer;
    if (read("%d", 42) != 42) return 6;
    signed char small = -3;
    float real = 2.5f;
    _Bool present = 1;
    if (mixed(0, small, 0xffffffffu, -9000000000L, 0xfedcba9876543210ULL, real, present)) return 1;
    int first = 4;
    if (sum(3, first++, 7, 9) != 20 || first != 5) return 2;
    int (*indirect)(int, ...) = sum;
    if (indirect(3, 1, 2, 3) != 6 || (*indirect)(2, 5, 6) != 11) return 3;
    return no_values(7) != 7 || sum(0) != 0 || addressed_tag(3, 5) != 8;
}
