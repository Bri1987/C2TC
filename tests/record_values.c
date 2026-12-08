#include <stddef.h>

typedef struct Pair { int x; int y; } Pair;
struct Box { int *pointer; Pair pair; int values[2]; int tail; };
struct Link { int value; struct Link *next; };
static Pair shift(Pair pair, int delta) { pair.x += delta; return pair; }
static struct Box copy_box(struct Box box) { box.pair.x++; box.values[0]++; return box; }
static Pair *locate(Pair *pair, int *calls) { ++*calls; return pair; }
int main(void) {
    Pair pair = {.y = 5, .x = 3};
    Pair next = shift(pair, 7);
    if (pair.x != 3 || next.x != 10 || next.y != 5) return 1;
    int value = 13;
    struct Box box = {&value, {2, 4}, {6, 8}, 10};
    struct Box clone = copy_box(box);
    if (box.pair.x != 2 || clone.pair.x != 3 || box.values[0] != 6 || clone.values[0] != 7) return 2;
    *clone.pointer = 17;
    if (*box.pointer != 17 || value != 17 || clone.tail != 10) return 3;
    Pair zero = {0};
    if (zero.x || zero.y || sizeof(Pair) != 2 * sizeof(int) || offsetof(struct Box, tail) <= offsetof(struct Box, values)) return 4;
    Pair *pointer = &pair;
    int calls = 0;
    locate(pointer, &calls)->y += 2;
    if (calls != 1 || pair.y != 7) return 5;
    /* 整个记录读取复制值；(*pointer).field 仍直接定位原记录。 */
    Pair deref_copy = *pointer;
    ++deref_copy.x;
    (*pointer).y += 1;
    if (deref_copy.x != 4 || pair.x != 3 || pair.y != 8 || deref_copy.y != 7) return 7;
    /* 拥有型记录的 write/write_at 仍复制源值，数组成员保持独立。 */
    struct Box *destination = &box;
    *destination = clone;
    destination->values[1] = 90;
    if (box.values[1] != 90 || clone.values[1] != 8 || box.pointer != clone.pointer) return 8;
    struct Box replacements[1] = {clone};
    struct Box *record_items = replacements;
    record_items[0] = box;
    record_items[0].values[0] = 91;
    if (replacements[0].values[0] != 91 || box.values[0] != 7 || clone.values[0] != 7) return 9;
    struct Link last = {9, NULL}, first = {3, &last};
    struct Link *link = &first;
    if (link->next->value != 9) return 6;
    link->next->value = 11;
    return last.value != 11;
}
