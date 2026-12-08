#include <stdarg.h>
#include <stdio.h>

static int calls;
static FILE *once(FILE *stream) { ++calls; return stream; }
static long forwarded(int unused, ...) {
    va_list args;
    va_start(args, unused);
    long result = va_arg(args, long);
    va_end(args);
    return result;
}

int main(void) {
    FILE *stream = fopen(__FILE__, "rb");
    if (!stream) return 1;
    if (fseek(stream, 3, SEEK_SET)) { fclose(stream); return 2; }
    long position = ftell(once(stream));
    long (*tell)(FILE *) = ftell;
    int valid = position == 3 && calls == 1 && tell(stream) == 3 &&
                forwarded(0, ftell(stream)) == 3 && sizeof(ftell(stream)) == sizeof(long);
    return fclose(stream) != 0 || !valid;
}
