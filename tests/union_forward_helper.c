#include <stdlib.h>
#include "union_forward.h"
union Hidden { int value; unsigned char bytes[4]; };
union Hidden *make_hidden(int value) {
    union Hidden *result = calloc(1, sizeof(union Hidden));
    if (result) result->value = value;
    return result;
}
int read_hidden(union Hidden *value) { return value->value; }
void destroy_hidden(union Hidden *value) { free(value); }
