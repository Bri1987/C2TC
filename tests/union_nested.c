#include <stddef.h>
struct Pair { int x, y; };
union Payload { struct Pair pair; int items[2]; long long bits; };
struct Frame { int lead; union Payload payload; int tail; };
static union Payload make_payload(int value) { union Payload result = {.pair = {value, value + 1}}; return result; }
int main(void) {
    struct Frame frame = {1, {.pair = {3, 4}}, 8};
    int *inner = &frame.payload.pair.y;
    int *elements = frame.payload.items;
    if ((void *)&frame.payload != (void *)&frame.payload.pair) return 4;
    elements[0] = 30;
    if (frame.payload.pair.x != 30 || *inner != 4) return 1;
    struct Frame replacement = {2, {.items = {5, 6}}, 9};
    frame = replacement;
    if (*inner != 6 || elements[0] != 5 || frame.tail != 9) return 2;
    union Payload array[2] = {{.items = {1, 2}}, {.pair = {3, 4}}};
    array[1].pair.x += 10;
    if (array[0].items[1] != 2 || array[1].items[0] != 13) return 3;
    struct Pair copied = make_payload(20).pair;
    return copied.x != 20 || copied.y != 21 || offsetof(struct Frame, tail) <= offsetof(struct Frame, payload);
}
