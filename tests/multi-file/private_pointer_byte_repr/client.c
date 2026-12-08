#include <string.h>
#include "record.h"
int main(void) {
    Box owner = create(), alias = {0};
    memcpy(&alias, &owner, sizeof(alias));
    int result = inspect(&alias);
    destroy(&owner);
    return result != 42;
}
