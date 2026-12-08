static int *observed;
static int read_live(void) { return *observed; }

static int preserve_evaluation(void) {
    int local = 7;
    observed = &local;
    return read_live();
}

static int constant_owned(void) {
    int local = 4;
    observed = &local;
    return 2 + 3;
}

static int copy_owned_scope(int value) {
    int local = value + 2;
    int guarded = 4;
    observed = &guarded;
    return local;
}

/* 比较/选择只读取未装箱的局部 Copy 值；受检调用仍须在清理前求值。 */
static int compare_owned_scope(int value) {
    int guarded = 4;
    observed = &guarded;
    return value > 3 && value < 9;
}
static int select_owned_scope(int value) {
    int guarded = 6;
    observed = &guarded;
    return value ? 17 : 23;
}

static int branches(int value) {
    if (value) return 11;
    else return 13;
}

static int native_sum(int left, int right) { return left + right; }
static int native_choose(int take, int left, int right) {
    return take ? left + 2 : right - 1;
}
static int native_call(int value) { return native_sum(value, 3); }
/* 未使用的 Ptr 形参仍有析构职责，不能只检查函数体。 */
static int unused_pointer(int *unused, int value) { return native_call(value); }

struct Item { int value; int data[2]; };
static int direct_pointer(int *pointer) { return *pointer; }
static int indexed_pointer(int *pointer, int index) { return pointer[index]; }
static int arrow_pointer(struct Item *item) { return item->value + item->data[1]; }
static int *choose_pointer(int take, int *left, int *right) { return take ? left : right; }
static int pointer_forward(int *pointer) {
    if (*pointer) goto end;
    *pointer = 17;
end:
    return *pointer;
}

static double floating_owned(void) {
    int local = 6;
    observed = &local;
    return 1.25 + 2.75;
}

int main(void) {
    int values[2] = {19, 23};
    struct Item item = {29, {31, 37}};
    int zero = 0;
    if (direct_pointer(values) != 19 || indexed_pointer(values, 1) != 23 ||
        arrow_pointer(&item) != 66 ||
        choose_pointer(1, &values[0], &values[1]) != &values[0] ||
        choose_pointer(0, &values[0], &values[1]) != &values[1] ||
        pointer_forward(&zero) != 17 || pointer_forward(&values[0]) != 19) return 2;
    if (preserve_evaluation() != 7 || constant_owned() != 5 || copy_owned_scope(7) != 9 ||
        branches(0) != 13 || branches(1) != 11 || floating_owned() != 4.0 ||
        native_sum(3, 4) != 7 || native_choose(1, 3, 9) != 5 ||
        native_choose(0, 3, 9) != 8 || native_call(4) != 7 ||
        unused_pointer(0, 4) != 7 || compare_owned_scope(5) != 1 ||
        compare_owned_scope(10) != 0 || select_owned_scope(1) != 17 ||
        select_owned_scope(0) != 23) return 1;
    observed = 0;
    return 0;
}
