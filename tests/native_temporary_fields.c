struct Pair { int x, y; };
union Choice { struct Pair pair; long raw; };
struct Envelope { struct Pair pair; int *pointer; };
struct Nested { struct Envelope item; int extra; };
struct Holder { union Choice choice; int *pointer; };
static int calls;
static int tick(void) { ++calls; return 0; }
static struct Envelope make_envelope(int *pointer) {
    ++calls;
    struct Envelope result = {{*pointer, *pointer + 1}, pointer};
    return result;
}
static struct Nested make_nested(int *pointer) {
    ++calls;
    struct Nested result = {make_envelope(pointer), 9};
    return result;
}
static union Choice make_choice(int x) {
    ++calls;
    union Choice result = {.pair = {x, x + 1}};
    return result;
}
static struct Holder make_holder(int *pointer) {
    ++calls;
    struct Holder result = {make_choice(*pointer), pointer};
    return result;
}
static int never(int *pointer) {
    return 0 && make_nested(pointer).item.pair.x;
}
int main(void) {
    int value = 7;
    if (make_nested(&value).item.pair.x != 7 || calls != 2) return 1;
    int *pointer = make_nested(&value).item.pointer;
    *pointer = 19;
    if (value != 19 || calls != 4) return 2;
    if (0 && make_nested(&value).item.pair.x) return 10;
    if (!(1 || make_nested(&value).item.pair.x)) return 11;
    if (0.0 && make_nested(&value).item.pair.x) return 17;
    if (!(0.25 || make_nested(&value).item.pair.x)) return 18;
    if ((0 && make_nested(&value).item.pair.x) && make_nested(&value).item.pair.x) return 19;
    if (!((1 || make_nested(&value).item.pair.x) || make_nested(&value).item.pair.x)) return 20;
    int skipped = (3 - 3) && make_nested(&value).item.pair.x;
    int truth = -7 || make_nested(&value).item.pair.x;
    if (skipped != 0 || truth != 1) return 12;
    int steps = 0;
    while (0 && make_nested(&value).item.pair.x) ++steps;
    for (int index = 0; 0 && make_nested(&value).item.pair.x; ++index) ++steps;
    do { ++steps; } while (0 && make_nested(&value).item.pair.x);
    int selected = (1 || make_nested(&value).item.pair.x) ? 9 : 8;
    if (steps != 1 || selected != 9 || never(&value) != 0) return 21;
    if (calls < 0 && make_nested(&value).item.pair.x) return 3;
    if (calls != 4) return 4;
    if (make_holder(&value).choice.pair.y != 20 || calls != 6) return 5;
    struct Envelope saved = make_nested(&value).item;
    if (*saved.pointer != 19 || saved.pair.x != 19 || calls != 8) return 6;
    int taken = 1 && make_nested(&value).item.pair.x;
    if (taken != 1 || calls != 10) return 13;
    int other = 0 || make_nested(&value).item.pair.y;
    if (other != 1 || calls != 12) return 14;
    if (tick() && make_nested(&value).item.pair.x) return 15;
    if (calls != 13) return 16;
    return 0;
}
