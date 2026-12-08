#include "native_external_api.h"
#include <string.h>

static int double_value(int value) { return value * 2; }
int main(void) {
    const char *text = "native";
    const char *(*echo)(const char *) = native_api_echo;
    if (echo != &native_api_echo || !native_api_is_echo(echo) || echo(text) != text) return 1;
    int values[] = {1, 2, 3};
    if (native_api_apply(values, 3, double_value) != 12 || values[2] != 6) return 2;
    char buffer[32];
    int (*format)(char *, size_t, const char *, ...) = native_api_format;
    if (format != &native_api_format || format(buffer, sizeof(buffer), "%s:%d", text, 6) != 8 ||
        strcmp(buffer, "native:6") != 0) return 3;
    return 0;
}
