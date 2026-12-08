#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct Pair { int x; int y; } Pair;
struct Nested { Pair pair; long total; };
enum DefaultCode { DEFAULT_NEGATIVE = -3, DEFAULT_POSITIVE = 3 };
struct PlainDefault { enum DefaultCode code; double ratio; Pair pair; };
struct MappedDefault { char tag; long double mapped; Pair pair; };
struct OwnedDefault { Pair pair; int *pointer; };
static struct Nested cached = {{8, 9}, 10};
static Pair advance(Pair value, int delta) { value.x += delta; return value; }
static Pair fetch(int count, ...) {
    va_list args;
    va_start(args, count);
    Pair value = va_arg(args, Pair);
    va_end(args);
    return value;
}
static int check_defaults(void) {
    struct PlainDefault value = {};
    struct PlainDefault values[3] = {[1] = {DEFAULT_POSITIVE, 2.5, {7, 9}}};
    struct PlainDefault boxed = {};
    struct PlainDefault *alias = &boxed;
    alias->pair.x = 11;
    struct MappedDefault mapped = {};
    struct OwnedDefault owned = {};
    if (value.code != 0 || value.ratio != 0.0 || value.pair.x != 0 || value.pair.y != 0) return 1;
    if (values[0].code != 0 || values[0].ratio != 0.0 || values[0].pair.y != 0 ||
        values[1].code != DEFAULT_POSITIVE || values[1].pair.x != 7 || values[1].pair.y != 9 ||
        values[2].ratio != 0.0 || values[2].pair.x != 0) return 2;
    if (boxed.code != 0 || boxed.pair.x != 11 || alias->pair.y != 0) return 3;
    return mapped.tag != 0 || mapped.mapped != 0.0L || mapped.pair.x != 0 ||
           owned.pair.y != 0 || owned.pointer != 0;
}
int main(void) {
    if (check_defaults()) return 6;
    Pair first = {3, 5};
    Pair (*call)(Pair, int) = advance;
    Pair second = call(first, 7), third = fetch(1, first);
    if (first.x != 3 || second.x != 10 || third.y != 5) return 1;
    struct Nested source = {first, 11}, copy = source;
    copy.pair.x = 20;
    if (source.pair.x != 3 || copy.total != 11) return 2;
    Pair local[2] = {{1, 2}, {3, 4}};
    local[1].x = 9;
    cached.pair.y++;
    if (local[0].x != 1 || local[1].x != 9 ||
        cached.pair.y != 10 || cached.total != 10) return 5;
    Pair items[2] = {first, second}, bytes_copy = {0};
    memcpy(&bytes_copy, &items[1], sizeof(Pair));
    if (bytes_copy.x != 10 || bytes_copy.y != 5) return 3;
    Pair *heap = malloc(sizeof(Pair));
    if (!heap) return 4;
    *heap = first;
    heap->y = 17;
    Pair saved = *heap;
    free(heap);
    return saved.x != 3 || saved.y != 17 || first.y != 5;
}
