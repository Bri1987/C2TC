static int persistent_value = 41;
static int *persistent_pointer = &persistent_value;
static int bump(int *p, int n) {
    *p += n;
    return (*p)++;
}
static int parameter(int value) {
    int *p = &value;
    *p += 4;
    return value;
}
static int *identity(int *p) { return p; }

static int static_indexed_read(int index) {
    static int values[3] = {7, 11, 13};
    static int *p = values;
    return p[index];
}

static int boxed_indexed_reads(void) {
    int values[4] = {3, 5, 7, 9};
    int *p = values;
    int **slot = &p;
    int index = 2;
    if (p[index] != 7 || identity(p)[1] != 5) return 16;
    *slot = values + 3;
    if (p[-1] != 7 || p[0] != 9) return 17;
    *slot = values;
    if (p[index] != 7) return 18;
    /* 全局、静态槽和拥有型元素分别走各自的读取路径。 */
    if (persistent_pointer[0] != 42 || static_indexed_read(2) != 13) return 19;
    int *pointers[2] = {values, values + 1};
    int **items = pointers;
    int ***items_slot = &items;
    int *copy = items[index - 1];
    *items_slot = pointers + 1;
    if (*copy != 5 || *items[-1] != 3) return 20;
    /* 同一数组的 RHS 读取必须在写入借用前完成。 */
    values[index] = values[0] + 8;
    pointers[0] = pointers[1];
    if (p[index] != 11 || pointers[0] != values + 1) return 21;
    return 0;
}
int main(void) {
    int x = 2;
    int y = x;
    int *p = &x;
    int *q = p;
    const int *read_only = q;
    if (bump(q, 3) != 5 || x != 6 || *read_only != 6 || y != 2) return 1;
    int **slot = &p;
    **slot = 12;
    if (x != 12 || *q != 12) return 2;
    int z = 9;
    *slot = &z;
    *p = 11;
    if (z != 11 || x != 12 || *q != 12) return 3;
    p = identity(q);
    if (p != q || p == 0 || !p || *p != 12) return 4;
    if ((p = q) != q || p != q) return 10;
    int *end = p + 1;
    if (end - p != 1 || !(p < end) || !(end >= p)) return 5;
    p += 1;
    --p;
    if (p != q) return 6;
    int *old = p++;
    if (old != q || p - q != 1) return 7;
    if (--p != q || parameter(3) != 7) return 8;
    int *empty = 0;
    if (empty || empty != 0 || empty == p) return 9;
    if ((empty && bump(q, 1)) || x != 12) return 11;
    /* 普通局部 Ptr 解引用仍保留 char 的窄化、前后缀结果与独立读取。 */
    char letter = 'a';
    char *letter_pointer = &letter;
    char letter_before = (*letter_pointer)++;
    char letter_after = (*letter_pointer += 2);
    --*letter_pointer;
    if (letter_before != 'a' || letter_after != 'd' || *letter_pointer != 'c') return 12;
    /* 全局句柄维持原读取/位置路径。 */
    int persistent_before = (*persistent_pointer)++;
    if (persistent_before != 41 || *persistent_pointer != 42 || persistent_value != 42) return 13;
    /* Ptr 负载的简单写入消费新别名；替换旧别名不能释放其指向的对象。 */
    int *targets[2] = {q, &z};
    int **target_items = targets;
    target_items[0] = &z;
    *target_items = q;
    target_items[1] = q;
    if (*targets[0] != 12 || *targets[1] != 12 || z != 11) return 14;
    /* 使用赋值结果仍走原值交接路径。 */
    if ((*target_items = &z) != &z || *targets[0] != 11) return 15;
    return boxed_indexed_reads();
}
