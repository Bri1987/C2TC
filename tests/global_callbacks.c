typedef long (*Operation)(long);
static long add(long value) { return value + 3; }
static long twice(long value) { return value * 2; }
static Operation selected = add;
static Operation callbacks[3] = { add, twice, 0 };
struct Entry { Operation action; int bias; };
static struct Entry entry = { twice, 5 };

typedef int *(*PointerOperation)(int *);
struct PointerEntry { PointerOperation action; int count; unsigned long serial; int *target; };
static int *identity(int *p) { return p; }
static struct PointerEntry pointer_entry = {identity, 0};
static PointerOperation choose_pointer(void) {
    ++pointer_entry.count;
    return identity;
}
static int *choose_target(int *next) {
    pointer_entry.target = next;
    ++pointer_entry.count;
    return pointer_entry.target;
}

static long run(long value) {
    static Operation saved = twice;
    return saved(value);
}

int main(void) {
    if (selected(4) != 7 || callbacks[1](4) != 8 || callbacks[2] != 0) return 1;
    selected = callbacks[1];
    callbacks[0] = add;
    entry.action = callbacks[0];
    pointer_entry.action = choose_pointer();
    pointer_entry.count = pointer_entry.count + 3;
    pointer_entry.serial = 0;
    int value = 9;
    if (pointer_entry.count != 4 || pointer_entry.serial != 0 ||
        pointer_entry.action(&value) != &value) return 2;
    struct PointerEntry local = {0, 0};
    struct PointerEntry *p = &local;
    local.action = choose_pointer();
    if (p->action(&value) != &value || pointer_entry.count != 5) return 3;
    pointer_entry.action = 0;
    if (pointer_entry.action != 0 || (pointer_entry.count = 7) != 7) return 4;
    local.target = &value;
    local.target = local.target;
    if (p->target != &value || (local.target = &value) != &value) return 5;
    pointer_entry.target = choose_target(&value);
    if (pointer_entry.count != 8 || pointer_entry.target != &value) return 6;
    pointer_entry.target = 0;
    if (pointer_entry.target != 0 || *local.target != 9) return 7;
    return !(selected(5) == 10 && entry.action(entry.bias) == 8 && run(9) == 18);
}
