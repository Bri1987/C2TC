#include "native_external_api.h"
#include <stdarg.h>
#include <stdio.h>

const char *native_api_echo(const char *text) { return text; }
int native_api_is_echo(const char *(*candidate)(const char *)) { return candidate == native_api_echo; }
int native_api_apply(int *values, size_t count, int (*transform)(int)) {
    int sum = 0;
    for (size_t i = 0; i < count; ++i) sum += values[i] = transform(values[i]);
    return sum;
}
int native_api_format(char *buffer, size_t size, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vsnprintf(buffer, size, format, args);
    va_end(args);
    return result;
}
