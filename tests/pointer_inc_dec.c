struct Cursor { int *value; };
static int global_values[4] = {10, 20, 30, 40};
static int *global_pointer = global_values;

static int direct_step_values(int *start) {
    int *p = start;
    int *a = p++, *b = p--, *c = ++p, *d = --p;
    return a != start || b != start + 1 || c != start + 1 || d != start || p != start;
}

static int boxed_step_values(int *start) {
    int *p = start;
    int **alias = &p;
    int *a = p++, *b = p--, *c = ++p, *d = --p;
    return a != start || b != start + 1 || c != start + 1 || d != start || *alias != start;
}

static int global_step_values(void) {
    int *a = global_pointer++, *b = global_pointer--;
    int *c = ++global_pointer, *d = --global_pointer;
    global_pointer++; --global_pointer;
    global_pointer += 2; global_pointer -= 2;
    return a != global_values || b != global_values + 1 ||
           c != global_values + 1 || d != global_values || global_pointer != global_values;
}

static int *static_step(int operation) {
    static int *p = global_values;
    switch (operation) {
        case 0: return p++;
        case 1: return p--;
        case 2: return ++p;
        default: return --p;
    }
}

static int **locate(int **slot, int *calls) {
    ++*calls;
    return slot;
}

static int unused_steps(int *start) {
    static int *saved = global_values;
    int *p = start;
    int **alias = &p;
    p++; --p;
    p += 2; p -= 2;
    saved++; --saved;
    saved += 2; saved -= 2;
    return *alias != start || saved != global_values;
}

int main(void) {
    int a[4] = {10, 20, 30, 40};
    int *p = a + 1;
    if (*p++ != 20 || *p != 30) return 1;
    if (*p-- != 30 || *p != 20) return 2;
    if (*++p != 30 || *--p != 20) return 3;
    p++; p--; ++p; --p;
    if (*p != 20) return 4;
    struct Cursor cursor = {a + 1};
    if (*cursor.value++ != 20 || *cursor.value != 30) return 5;
    if (*--cursor.value != 20) return 6;
    cursor.value++; cursor.value--;
    int *boxed = a + 1;
    int **slot = &boxed;
    if (*boxed++ != 20 || *boxed != 30) return 7;
    if (*--boxed != 20) return 8;
    boxed++; boxed--;
    if (*(*slot)++ != 20 || **slot != 30) return 9;
    if (*--*slot != 20) return 10;
    (*slot)++; (*slot)--;
    int calls = 0;
    if (*(*locate(slot, &calls))++ != 20 || calls != 1 || *boxed != 30)
        return 11;
    if (*--*locate(slot, &calls) != 20 || calls != 2) return 12;
    if (direct_step_values(a) || boxed_step_values(a) || global_step_values() || unused_steps(a)) return 13;
    if (static_step(0) != global_values || static_step(1) != global_values + 1 ||
        static_step(2) != global_values + 1 || static_step(3) != global_values) return 14;
    unsigned char bytes[3] = {0};
    unsigned char *output = bytes;
    unsigned char **output_alias = &output;
    *output++ = '\r';
    *output++ = '\n';
    if (bytes[0] != '\r' || bytes[1] != '\n' || *output_alias != bytes + 2) return 15;
    int *items[3] = {a, a + 1, a + 2};
    int **cursor_items = items;
    int ***items_alias = &cursor_items;
    int **first_items = cursor_items++;
    if (*first_items != a || **items_alias != a + 1) return 16;
    return *p != 20 || *cursor.value != 20 || **slot != 20;
}
