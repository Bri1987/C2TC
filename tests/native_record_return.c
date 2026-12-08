struct Pair { int x, y; };
struct Nested { struct Pair pair; int tag; };
struct Owner { struct Pair pair; int *pointer; };
static struct Pair cached = {11, 13};
static struct Pair local_copy(int n) {
    struct Pair value = {n, n + 1};
    int guarded = 4;
    int *alias = &guarded;
    *alias = 8;
    return value;
}
static struct Pair nested_copy(struct Nested value) { return value.pair; }
static struct Pair owned_copy(struct Owner value) { return value.pair; }
static struct Pair global_copy(void) { return cached; }
static struct Pair checked_copy(struct Pair *value) { return *value; }
static struct Pair indexed_copy(struct Pair values[2], int i) { return values[i]; }
static int sum(struct Pair value) { return value.x + value.y; }
static int scalar_call(struct Pair value) {
    if (sum(value) == 7) return 1;
    return 0;
}
static struct Pair select_copy(struct Pair a, struct Pair b, int select) {
    return select ? a : b;
}
static int created;
static struct Pair make_pair(int n) {
    ++created;
    struct Pair value = {n, n + 1};
    return value;
}
static struct Pair forward_pair(int n) { return make_pair(n); }
static struct Pair choose_pair(int take) {
    return take ? make_pair(50) : make_pair(60);
}
static struct Pair comma_copy(struct Pair a, struct Pair b) { return (a = b, a); }
static struct Pair assignment_copy(struct Pair a, struct Pair b) { return a = b; }
static int temporary_field(int n) { return make_pair(n).y; }
static struct Nested make_nested(int n) {
    struct Nested value = {make_pair(n), 3};
    return value;
}
static struct Pair nested_temporary(int n) { return make_nested(n).pair; }
int main(void) {
    int external = 6;
    struct Pair first = {3, 4};
    struct Nested nested = {{5, 7}, 9};
    struct Owner owner = {{17, 19}, &external};
    struct Pair a = local_copy(4), b = nested_copy(nested), c = owned_copy(owner);
    struct Pair d = global_copy();
    struct Pair guarded = {23, 29};
    struct Pair e = checked_copy(&guarded);
    struct Pair items[2] = {{31, 37}, {41, 43}};
    struct Pair f = indexed_copy(items, 1);
    struct Pair chosen = select_copy(first, a, 1);
    if (a.x != 4 || a.y != 5 || b.x != 5 || b.y != 7 || c.x != 17 ||
        d.y != 13 || e.x != 23 || f.y != 43 || chosen.y != 4 ||
        scalar_call(first) != 1) return 1;
    a.x = 99;
    b.x = 101;
    if (first.x != 3 || nested.pair.x != 5 || owner.pair.x != 17 ||
        *owner.pointer != 6 || guarded.x != 23) return 2;
    struct Pair made = forward_pair(70), left = choose_pair(1), right = choose_pair(0);
    struct Pair sequence = comma_copy(first, made), assigned = assignment_copy(first, made);
    struct Pair chained = first = made = left;
    first = first;
    struct Pair temporary = nested_temporary(80);
    if (made.x != 50 || first.x != 50 || chained.y != 51 || left.x != 50 ||
        right.y != 61 || sequence.x != 70 || assigned.y != 71 ||
        temporary.x != 80 || temporary_field(90) != 91 || created != 5) return 3;
    made.x = 100;
    if (first.x != 50 || chained.x != 50 || left.x != 50 || sequence.x != 70) return 4;
    return 0;
}
