typedef struct Pair { int x, y; } Pair;
struct Nested { Pair pair; int tag; };
struct Owner { int *pointer; int tag; };
struct Container { Pair values[2]; int *pointer; };
static Pair cached[2] = {{8, 9}, {10, 11}};
static int indexed(int index) {
    Pair values[3] = {{1, 2}, {3, 4}, {0, 0}};
    if (values[index].x) return values[index].y;
    return 0;
}
static Pair copied(int index) {
    Pair values[2] = {{1, 2}, {3, 4}};
    Pair copy = values[index];
    copy.x = 20;
    if (values[index].x != 3) copy.y = 0;
    return copy;
}
static int loop(void) {
    Pair values[3] = {{1, 2}, {3, 4}, {0, 0}};
    int index = 0, total = 0;
    while (values[index].x) { total += values[index].x; ++index; }
    return total;
}
static int from_field(struct Container value) {
    if (value.values[1].x) return value.values[1].y;
    return 0;
}
static int crossed(int mode) {
    int result = 0;
    switch (mode) {
    case 0:;
        Pair values[2] = {{3, 5}, {7, 9}};
        result = values[0].x;
    case 1: result += 4; break;
    default: break;
    }
    return result;
}
static int jump(int change) {
    Pair values[2] = {{1, 2}, {3, 4}};
    if (change) goto use;
    values[0].x = 5;
use:
    return values[0].x + values[1].y;
}
static int scalar_jump(int change) {
    unsigned char values[4] = {0};
    if (change) goto use;
    values[1] = 9;
use:
    return values[0] + values[1];
}
static int string_jump(int change) {
    unsigned char remain[4] = {0};
    char name[5] = "wxyz";
    if (change) goto use;
    remain[1] = 9;
use:
    return remain[0] + remain[1] + (name[0] == 'w') + (name[4] == '\0');
}
static int partial_jump(void) {
    Pair values[3] = {[1] = {.y = 5, .x = 4}};
    struct Nested nested = {{2, 3}, 7};
    goto use;
    values[1].x = 99;
use:
    return values[0].x + values[1].x + values[1].y + values[2].y + nested.pair.y;
}
static int calls;
static int next(void) { return ++calls; }
static int initialized_jump(void) {
    Pair values[2] = {{next(), next()}, {next(), next()}};
    goto use;
use:
    return values[0].x + values[0].y + values[1].x + values[1].y;
}
static int matrix_jump(void) {
    int values[2][2] = {{1, 2}, {3, 4}};
    goto use;
use:
    return values[0][1] + values[1][0];
}
static int guarded_jump(int *pointer) {
    int values[2] = {*pointer, 5};
    goto use;
use:
    return values[0] + values[1];
}
int main(void) {
    Pair picked = copied(1);
    Pair defaults[3] = {[1] = {4, 5}};
    struct Nested nested[2] = {{{3, 5}, 7}, {{9, 11}, 13}};
    int number = 9;
    struct Owner owners[2] = {{&number, 1}, {&number, 2}};
    struct Container container = {{{2, 3}, {4, 5}}, &number};
    if (indexed(1) != 4 || loop() != 4 || picked.x != 20 || picked.y != 4 ||
        defaults[0].x != 0 || defaults[1].y != 5 || defaults[2].x != 0 ||
        nested[1].pair.x != 9 || cached[1].y != 11) return 1;
    if (from_field(container) != 5 || crossed(0) != 7 || crossed(1) != 4 ||
        jump(1) != 5 || jump(0) != 9 || *owners[1].pointer != 9 ||
        container.values[0].x != 2 || *container.pointer != 9) return 2;
    if (scalar_jump(0) != 9 || scalar_jump(1) != 0 || string_jump(0) != 11 ||
        string_jump(1) != 2 || partial_jump() != 12 ||
        initialized_jump() != 10 || calls != 4 || matrix_jump() != 5 ||
        guarded_jump(&number) != 14) return 3;
    return 0;
}
