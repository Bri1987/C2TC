typedef struct { int value; int items[2]; } Pair;
typedef union { unsigned int word; unsigned char bytes[sizeof(unsigned int)]; } Bits;
struct Holder {
    union { struct { int x, y; }; int values[2]; };
    struct { Pair pair; } named;
};
struct Color {
    struct { float x, y, z; };
    struct { float r, g, b; };
};

static struct Color color(float x) {
    return (struct Color){x, x + 1, x + 2};
}

int main(void) {
    struct Color c = color(1);
    struct Color d = {.g = 4};
    if (c.x != 1 || c.z != 3 || c.r != 0 || d.x != 0 ||
        d.r != 0 || d.g != 4 || d.b != 0) return 6;
    struct Holder value = {.x = 3, .y = 4, .named = {{5, {6, 7}}}};
    int *y = &value.y;
    *y = 40;
    if (value.values[1] != 40 || value.named.pair.items[1] != 7) return 1;
    struct Holder replacement = {.x = 30, .y = 50, .named = {{8, {9, 10}}}};
    value = replacement;
    if (*y != 50 || value.values[0] != 30) return 2;
    Pair copy = value.named.pair;
    copy.items[1] = 100;
    if (value.named.pair.items[1] != 10 || copy.items[1] != 100) return 3;
    struct { int x; Pair pair; } local = {4, {5, {6, 7}}};
    int *p = &local.pair.items[1];
    *p = 70;
    Bits bits = {.word = 0};
    bits.bytes[0] = 1;
    return local.pair.items[1] != 70 || bits.bytes[0] != 1;
}
