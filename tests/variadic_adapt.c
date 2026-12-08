#include <stdarg.h>
/* 只运行 refcount；原签名由 FnSig 适配，不执行原生 C 的不兼容调用。 */
static int subtract(int start, ...) {
    va_list args;
    va_start(args, start);
    int delta = va_arg(args, int);
    va_end(args);
    return start - delta;
}
int main(void) {
    int (*function)(int, ...) = subtract;
    return function(0, 1) != -1;
}
