#include <stdlib.h>
#include <string.h>

struct Item { int first; int second; };

static void *pass_pointer(void *pointer) { return pointer; }

int main(void) {
    struct Item item = {3, 5};
    void *whole = &item, *field = &item.first, *other = &item.second;
    if (whole != field || memcmp(&whole, &field, sizeof whole) != 0) return 1;
    if (memcmp(&field, &other, sizeof field) == 0) return 2;
    unsigned char *bytes = (unsigned char *)&item;
    void *offset = bytes + sizeof(int);
    if (offset != other || memcmp(&offset, &other, sizeof offset) != 0) return 3;
    void *copy = 0;
    unsigned char saved[sizeof whole];
    memcpy(saved, &whole, sizeof whole);
    memcpy(&copy, saved, sizeof copy);
    if (copy != whole || memcmp(&copy, &whole, sizeof copy) != 0) return 4;

    struct Item *restored = pass_pointer(copy);
    unsigned char *restored_bytes = copy;
    void *erased_bytes = restored_bytes;
    unsigned char *again = erased_bytes;
    if (restored != &item || restored->second != 5 ||
        erased_bytes != whole || again != restored_bytes) return 7;

    unsigned char *a = malloc(4096), *b = malloc(4096);
    if (!a || !b) { free(a); free(b); return 5; }
    int result = 0;
    // Both directions exercise nearby allocation identities without assuming their order.
    for (size_t i = 0; i < 4096; ++i) {
        unsigned char *p = a + i, *q = b + i;
        if ((p != b && memcmp(&p, &b, sizeof p) == 0) ||
            (q != a && memcmp(&q, &a, sizeof q) == 0)) {
            result = 6;
            break;
        }
    }
    free(a); free(b);
    return result;
}
