#include <stdarg.h>
int native_vsum(int count, va_list args) {
    int sum = 0;
    for (int i = 0; i < count; ++i) {
        sum += va_arg(args, int);
        sum += (int)va_arg(args, double);
    }
    return sum;
}
int native_sum(int count, ...) {
    va_list args;
    va_start(args, count);
    int result = native_vsum(count, args);
    va_end(args);
    return result;
}
int native_invoke(int (*callback)(int, ...)) {
    return callback(10, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5,
                    6, 6.5, 7, 7.5, 8, 8.5, 9, 9.5, 10, 10.5);
}
