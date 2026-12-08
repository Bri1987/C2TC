#include <stdarg.h>

typedef int (*VarFn)(int, ...);
extern int native_sum(int count, ...);
extern int native_vsum(int count, va_list args);
extern int native_invoke(VarFn callback);
static int forward(int count, ...) {
    va_list args;
    va_start(args, count);
    int result = native_vsum(count, args);
    va_end(args);
    return result;
}
static int counted(int marker, ...) {
    va_list args;
    va_start(args, marker);
    int result = native_vsum(va_arg(args, int), args);
    va_end(args);
    return result;
}
int main(void) {
    VarFn external = native_sum, user = forward;
    if (external != native_sum || user != forward) return 1;
    if (native_invoke(external) != 110 || native_invoke(user) != 110) return 2;
    if (counted(0, 2, 3, 3.5, 5, 5.5) != 16) return 3;
    return forward(2, 3, 3.5, 5, 5.5) != 16;
}
