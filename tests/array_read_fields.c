struct Pair { int x, y; };
struct Owner { int value; int *pointer; struct Pair pair; };
struct Holder { struct Owner items[2]; };
struct PairHolder { struct Pair items[2]; };

static int sum(void) {
    int number = 0;
    struct Owner values[2] = {{1, &number, {2, 3}}, {3, &number, {4, 5}}};
    return values[0].value + values[1].value;
}
static int nested(void) {
    int number = 0;
    struct Owner values[2] = {{1, &number, {2, 3}}, {3, &number, {4, 5}}};
    return values[0].pair.x + values[1].pair.y;
}
static int field_array(void) {
    int number = 0;
    struct Holder holder = {{{1, &number, {2, 3}}, {3, &number, {4, 5}}}};
    return holder.items[0].pair.x + holder.items[1].value;
}
static int updates(void) {
    int number = 0;
    struct Owner values[2] = {{1, &number, {2, 3}}, {3, &number, {4, 5}}};
    values[0].value = 7;
    values[0].value += 2;
    ++values[0].pair.x;
    int previous = values[1].value++;
    return values[0].value + values[0].pair.x + previous + values[1].value;
}
static int index_update(void) {
    int number = 0;
    struct Owner values[2] = {{1, &number, {2, 3}}, {3, &number, {4, 5}}};
    struct Owner indexes[1] = {{0, &number, {0, 0}}};
    int selected = values[indexes[0].value++].value;
    return selected + indexes[0].value;
}
static int copied(void) {
    int number = 0;
    struct Owner values[2] = {{1, &number, {2, 3}}, {3, &number, {4, 5}}};
    struct Owner copy = values[0];
    copy.value = 20;
    int *alias = values[1].pointer;
    *alias = 8;
    return copy.value + values[0].value + *copy.pointer;
}
static int copied_pair(void) {
    struct PairHolder holder = {{{2, 3}, {5, 7}}};
    struct Pair copy = holder.items[1];
    copy.x = 11;
    return copy.x + holder.items[1].x + copy.y;
}
static int select_item(struct Holder *holder, int *calls) {
    ++*calls;
    holder->items[1].value = 17;
    return 1;
}
static int boxed_index_call(void) {
    int number = 0, calls = 0;
    struct Holder holder = {{{1, &number, {2, 3}}, {3, &number, {4, 5}}}};
    int selected = holder.items[select_item(&holder, &calls)].pair.x;
    return selected + holder.items[1].value + calls;
}
int main(void) {
    if (sum() != 4 || nested() != 7 || field_array() != 5) return 1;
    if (updates() != 19 || index_update() != 2 || copied() != 29 || copied_pair() != 23) return 2;
    if (boxed_index_call() != 22) return 3;
    return 0;
}
