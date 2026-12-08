struct Frame { int values[3]; int *pointer; };
static int calls;
static int cached[3] = {4, 5, 6};
static int next_index(void) { ++calls; return 1; }
static int plain(int index) {
    int values[4] = {1, 2, 3, 0};
    if (values[index]) return values[index];
    return 0;
}
static int field(struct Frame value, int index) {
    if (value.values[index]) return value.values[index];
    return 0;
}
static int update(struct Frame value) {
    if (value.values[0]++ != 2) return 0;
    return value.values[0];
}
static int loops(void) {
    int values[4] = {1, 2, 3, 0};
    int index = 0, total = 0;
    while (values[index]) { total += values[index]; ++index; }
    for (index = 0; values[index]; ++index) {
        if (index == 1) continue;
        total += values[index];
    }
    index = 3;
    do { --index; total += values[index]; } while (index > 0 && values[index]);
    return total;
}
static int stepped(void) {
    int values[2] = {2, 7};
    if (values[next_index()]) return calls;
    return 0;
}
static int bumped(void) {
    int values[2] = {2, 5};
    int index = 0;
    if (values[index++]) return index;
    return 0;
}
static int checked_index(int *index) {
    int values[2] = {3, 5};
    if (values[*index]) return values[*index];
    return 0;
}
static int checked_base(int *values, int index) {
    if (values[index]) return values[index];
    return 0;
}
static int global(int index) {
    if (cached[index]) return cached[index];
    return 0;
}
static int local_updates(void) {
    int values[3] = {1, 4, 6};
    values[values[0]++] += 2;
    values[(values[0] = 1)] = 3;
    int old = values[1]++;
    struct Item { int value; } records[2] = {{7}, {8}};
    const int fixed[2] = {9, 10};
    enum Flag { Off, On } flags[2] = {Off, On};
    records[values[0]].value += fixed[flags[1]];
    return old == 3 && values[0] == 1 && values[1] == 4 && records[1].value == 18;
}
int main(void) {
    int index = 1, number = 9;
    struct Frame value = {{2, 4, 6}, &number};
    int escaped[2] = {7, 8};
    if (plain(1) != 2 || field(value, 2) != 6 || update(value) != 3 ||
        loops() != 16 || stepped() != 1 || bumped() != 1 || calls != 1) return 1;
    if (checked_index(&index) != 5 || checked_base(escaped, 1) != 8 ||
        global(1) != 5 || value.values[0] != 2 || *value.pointer != 9 || !local_updates()) return 2;
    return 0;
}
