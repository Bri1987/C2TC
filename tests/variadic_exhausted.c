#include <stdarg.h>
static int read_two(int tag, ...) {
    va_list args;
    va_start(args, tag);
    int first = va_arg(args, int);
    int second = va_arg(args, int);
    va_end(args);
    return first + second;
}
int main(void) { return read_two(0, 1); }
