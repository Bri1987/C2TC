#include <string.h>
#include "record.h"
static int alias_has_pointer(const Box *box);
int main(void) {
    Box owner = create(), alias = {0};
    memcpy(&alias, &owner, sizeof(alias));
    int result = inspect(&alias);
    int same_pointer = alias_has_pointer(&alias) && box_has_pointer(&alias);
    destroy(&owner);
    return result != 42 || !same_pointer;
} static int alias_has_pointer(const Box *box) { return box->pointer != 0; }
