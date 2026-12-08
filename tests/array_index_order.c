struct Item { int index; int *pointer; int value; };
struct Holder { struct Item items[2]; };
static int calls;
static int pick(int index) { ++calls; return index; }
static int read_increment(void) {
    int number = 0;
    struct Item values[2] = {{0, &number, 2}, {1, &number, 4}};
    int selected = values[values[0].index++].value;
    return selected + values[0].index;
}
static int write_read_index(void) {
    int number = 0;
    struct Item values[2] = {{0, &number, 2}, {1, &number, 4}};
    values[values[0].index].value = 9;
    return values[0].value;
}
static int write_increment(void) {
    int number = 0;
    struct Item values[2] = {{0, &number, 2}, {1, &number, 4}};
    values[values[0].index++].value += 5;
    return values[0].value + values[0].index;
}
static int copy_whole(void) {
    int number = 3;
    struct Item values[2] = {{0, &number, 2}, {1, &number, 4}};
    struct Item copy = values[values[0].index++];
    copy.value += 10;
    return copy.value + values[0].value + values[0].index + *copy.pointer;
}
static int field_path(void) {
    int number = 0;
    struct Holder holder = {{{0, &number, 2}, {1, &number, 4}}};
    int selected = holder.items[holder.items[0].index++].value;
    return selected + holder.items[0].index;
}
static int call_index(void) {
    int number = 0;
    struct Item values[2] = {{0, &number, 2}, {1, &number, 4}};
    int selected = values[pick(values[0].index++)].value;
    return selected + values[0].index;
}
int main(void) {
    if (read_increment() != 3 || write_read_index() != 9 || write_increment() != 8) return 1;
    if (copy_whole() != 18 || field_path() != 3 || call_index() != 3 || calls != 1) return 2;
    return 0;
}
