#include <stdarg.h>
static va_list cursor;
static long sum(int count, ...) {
    va_start(cursor, count);
    long total = 0;
    for (int i = 0; i < count; ++i) total += va_arg(cursor, long);
    va_end(cursor);
    return total;
}
int main(void) { return !(sum(3, 2L, 4L, 8L) == 14 && sum(1, 9L) == 9); }
