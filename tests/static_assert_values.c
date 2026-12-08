#include <assert.h>
#include <stddef.h>
#define SOURCE_ASSERT(c, text) _Static_assert(c, text)
_Static_assert(sizeof(int) == 4, "global assertion payload");
SOURCE_ASSERT(sizeof(unsigned long long) == 8, "macro assertion payload");
static_assert(sizeof(char) == 1, "header assertion payload");
struct Layout {
    int value;
    _Static_assert(sizeof(short) == 2, "nested assertion payload");
    int data[2];
};
_Static_assert(sizeof(struct Layout) == 3 * sizeof(int), "record assertion payload");
_Static_assert(offsetof(struct Layout, data) == sizeof(int), "offset assertion payload");
_Static_assert(1, "braces {value}; quote \"; slash \\; utf8 中文f");
int main(void) {
    struct Layout value = {1, {2, 3}};
    return value.value != 1 || value.data[1] != 3;
}
