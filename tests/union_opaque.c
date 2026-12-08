#include <string.h>
union Opaque;
struct Hidden;
struct Pair { int x, y; };
static union Opaque *identity(union Opaque *pointer) { return pointer; }
int main(void) {
    union Opaque *pointer = 0;
    if (identity(pointer) != pointer) return 1;
    struct Pair pair = {7, 9};
    pointer = (union Opaque *)&pair;
    void *erased = identity(pointer);
    struct Hidden *other_tag = (struct Hidden *)erased;
    erased = other_tag;
    struct Pair *restored = erased;
    restored->x = 11;
    struct Pair copy = {0};
    memcpy(&copy, pointer, sizeof(copy));
    return copy.x != 11 || copy.y != 9 || restored != &pair;
}
