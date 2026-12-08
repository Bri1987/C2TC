#include <stdarg.h>

/* 作为普通 C 单元编译，用于核对 TrustC 的参数、返回和原生变参 ABI。 */
long double native_real_add(long double left, long double right) {
    return left + right;
}

long double native_real_total(int count, ...) {
    va_list args;
    va_start(args, count);
    long double result = 0.0L;
    for (int i = 0; i < count; ++i) result += va_arg(args, long double);
    va_end(args);
    return result;
}

void native_real_store(long double *target, long double value) { *target = value; }
