#include <stdarg.h>
static void save(va_list *out, int tag, ...) { va_start(*out, tag); }
int main(void) {
    va_list cursor;
    save(&cursor, 0, 7);
    int value = va_arg(cursor, int);
    va_end(cursor);
    return value;
}
