#include <stdlib.h>
#include "record.h"
struct Private { int value; char *unused; };
Box create(void) {
    Box box = {malloc(sizeof(Private))};
    box.pointer->value = 42;
    box.pointer->unused = 0;
    return box;
}
int inspect(const Box *box) { return box->pointer->value; }
void destroy(Box *box) { free(box->pointer); box->pointer = 0; }
