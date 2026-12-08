struct Pair { int x, y; };
struct Envelope { struct Pair pair; int *pointer; };
struct Wrapper { int pad; struct Envelope value; };
struct Qualified { volatile int value; char letter; };
static struct Envelope shared = {{29, 31}, 0};
static int calls;
static struct Pair make_pair(int value) {
    ++calls;
    struct Pair result = {value, value + 1};
    return result;
}
static struct Envelope make_owned(int *pointer) {
    ++calls;
    struct Envelope result = {{*pointer, 9}, pointer};
    return result;
}
static int plain_read(struct Pair value) { return value.x; }
static struct Pair nested_read(struct Envelope value) { return value.pair; }
int main(void) {
    int value = 7;
    struct Pair first = {3, 5};
    struct Envelope owned = {{11, 13}, &value};
    struct Pair copy = nested_read(owned);
    copy.x = 20;
    if (plain_read(first) != 3 || first.y != 5 ||
        copy.x != 20 || owned.pair.x != 11) return 1;
    if (make_pair(8).y != 9 || calls != 1) return 2;
    struct Pair made = make_owned(&value).pair;
    if (made.x != 7 || calls != 2) return 3;
    int *alias = make_owned(&value).pointer;
    *alias = 17;
    if (value != 17 || calls != 3 || *owned.pointer != 17) return 4;
    int from_checked = make_pair(*owned.pointer).x;
    *owned.pointer = 23;
    if (from_checked != 17 || value != 23 || calls != 4) return 7;
    struct Pair items[2] = {{2, 4}, {6, 8}};
    if (items[1].x != 6 || items[0].y != 4) return 5;
    struct Qualified qualified = {6, 'A'};
    int observed = qualified.value;
    if (observed != 6 || qualified.letter != 'A') return 6;
    int *nested = &owned.pair.x;
    if (owned.pair.x != 11 || (*nested = 31, 0) || owned.pair.x != 31) return 8;
    struct Wrapper wrapper = {2, {{3, 5}, &value}};
    int *deep = &wrapper.value.pair.y;
    *deep = 37;
    if (wrapper.value.pair.y != 37 || wrapper.pad != 2 ||
        wrapper.value.pair.x != 3) return 9;
    int *global_field = &shared.pair.x;
    *global_field = 41;
    if (shared.pair.x != 41 || shared.pair.y != 31) return 10;
    return 0;
}
