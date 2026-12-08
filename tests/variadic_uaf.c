#include <stdarg.h>
#include <stdlib.h>
static int read_freed(int tag, ...) {
    va_list args;
    va_start(args, tag);
    int *value = va_arg(args, int *);
    free(value);
    va_end(args);
    return *value;
}
int main(void) {
    int *value = malloc(sizeof(int));
    *value = 7;
    return read_freed(0, value);
}
