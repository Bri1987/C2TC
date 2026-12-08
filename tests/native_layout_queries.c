#include <stddef.h>
struct Pair { int x, y; };
struct Nested { struct Pair pair; long tail; };
struct __attribute__((aligned(32))) Aligned { unsigned char lead; int value; };
struct Owner { int *pointer; int value; };
struct Container { struct Pair items[2]; };
struct Keywords { int new; int type; };
union Item { int number; unsigned char bytes[8]; };
enum Wide { Zero, High = 1ULL << 40 };
typedef struct Pair PairAlias;
typedef int Row[3];
typedef int (*Callback)(int);
typedef int StrongInt __attribute__((aligned(16)));
struct Special { StrongInt value; char tail; };
static int probe_calls;
static int queried(void) { ++probe_calls; return 1; }
static size_t unevaluated(void) {
    return sizeof(*(int *)0) + sizeof(++probe_calls) + sizeof(queried());
}
static size_t selected_layout(int take) {
    return take ? sizeof(((struct Owner *)0)->pointer)
                : offsetof(struct Container, items[1].y);
}
static int query_forward(void) {
    int value = 1;
    if (sizeof(*(int *)0) == sizeof(int)) goto end;
    value = 0;
end:
    return value;
}
static size_t query_with_owner(int *unused) { return sizeof(*(int *)0); }
int main(void) {
    int calls = 0;
    if (sizeof(struct Pair) != sizeof(int) * 2 || sizeof(PairAlias) != sizeof(struct Pair) ||
        _Alignof(struct Pair) != _Alignof(int) || sizeof(struct Nested) != sizeof(struct Pair) + sizeof(long)) return 1;
    if (sizeof(Row) != sizeof(int) * 3 || _Alignof(Row) != _Alignof(int) ||
        sizeof(enum Wide) != sizeof(unsigned long) || _Alignof(enum Wide) != _Alignof(unsigned long)) return 2;
    if (sizeof(int *) != sizeof(void *) || sizeof(Callback) != sizeof(void *) ||
        sizeof(struct Owner) != sizeof(int *) * 2 || sizeof(union Item) != 8) return 3;
    if (sizeof(struct Aligned) != 32 || _Alignof(struct Aligned) != 32 ||
        _Alignof(StrongInt) != 16 || sizeof(struct Special) != 16 || _Alignof(struct Special) != 16) return 4;
    if (offsetof(struct Pair, y) != sizeof(int) || offsetof(struct Nested, pair.y) != sizeof(int) ||
        offsetof(struct Container, items[1].y) != sizeof(struct Pair) + sizeof(int) ||
        offsetof(struct Keywords, new) != 0 || offsetof(struct Keywords, type) != sizeof(int)) return 5;
    if (offsetof(struct Container, items[-1].y) != (size_t)-sizeof(int) ||
        sizeof(++calls) != sizeof(int) || calls != 0) return 6;
    if (unevaluated() != sizeof(int) * 3 || probe_calls ||
        selected_layout(1) != sizeof(void *) ||
        selected_layout(0) != sizeof(struct Pair) + sizeof(int) ||
        !query_forward() || query_with_owner(0) != sizeof(int)) return 7;
    return 0;
}
