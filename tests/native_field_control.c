struct Pair { int x, y; };
struct Frame { struct Pair pair; int *pointer; };
static int choose(struct Pair value) {
    if (value.x > 0) return value.y;
    return 0;
}
static int with_guard(int n) {
    struct Pair local = {n, n + 1};
    int guarded = 1;
    int *alias = &guarded;
    *alias = 9;
    return local.y;
}
static int owned_return(struct Frame value) {
    if (value.pair.x) return value.pair.y;
    return 0;
}
static int checked_return(struct Pair *value) {
    if (value->x) return value->y;
    return 0;
}
static int indexed(int *index) {
    struct Pair values[2] = {{1, 7}, {2, 9}};
    if (values[*index].x) return values[*index].y;
    return 0;
}
static int loops(struct Pair state) {
    int total = 0;
    while (state.x > 0) {
        total += state.x;
        --state.x;
    }
    for (state.x = 0; state.x < 4; ++state.x) {
        if (state.x == 2) continue;
        total += state.x;
    }
    do {
        total += state.y;
        --state.y;
    } while (state.y > 0);
    return total;
}
int main(void) {
    int number = 6, index = 1;
    struct Pair pair = {3, 5};
    struct Frame owner = {{1, 8}, &number};
    if (choose(pair) != 5 || with_guard(4) != 5 ||
        owned_return(owner) != 8 || checked_return(&pair) != 5 ||
        indexed(&index) != 9 || loops(pair) != 25) return 1;
    return 0;
}
