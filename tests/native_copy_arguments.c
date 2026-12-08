typedef struct Pair { int x, y; } Pair;
struct Owned { int *pointer; };

static int total(const Pair a, Pair b) { return a.x + b.y; }
static int read_owned(struct Owned a, struct Owned b) {
    return *a.pointer + *b.pointer;
}
static Pair replace(Pair *p) {
    *p = (Pair){10, 20};
    return *p;
}
static int check_plain(void) {
    Pair p = {3, 4};
    if (total(p, p) != 7) return 1;
    int (*call)(Pair, Pair) = total;
    if (call(p, p) != 7) return 2;
    return 0;
}
static int check_effects(void) {
    Pair p = {3, 4};
    int result = total(p, replace(&p));
    /* C 允许两种实参求值顺序；转译器仍保持此前选择的物化顺序。 */
    return (result != 23 && result != 30) || p.x != 10 || p.y != 20;
}
static int check_owned(void) {
    int value = 9;
    struct Owned item = {&value};
    return read_owned(item, item) != 18;
}
int main(void) {
    if (check_plain()) return 1;
    if (check_effects()) return 2;
    return check_owned();
}
