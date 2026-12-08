#include <math.h>
#include <stdarg.h>

typedef double (*Math)(double);
typedef int (*Update)(int *);
static double half(double value) { return value / 2.0; }
static int increment(int *value) { return ++*value; }
static double invoke_math(double value, ...) {
    va_list arguments;
    va_start(arguments, value);
    Math function = va_arg(arguments, Math);
    va_end(arguments);
    return function(value);
}
static int invoke_update(int *value, ...) {
    va_list arguments;
    va_start(arguments, value);
    Update function = va_arg(arguments, Update);
    va_end(arguments);
    return function(value);
}
int main(void) {
    if (invoke_math(0.0, cos) != 1.0 || invoke_math(8.0, half) != 4.0) return 1;
    int value = 5;
    return invoke_update(&value, increment) != 6 || value != 6;
}
