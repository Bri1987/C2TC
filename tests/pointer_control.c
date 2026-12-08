static int *locate(int **slot, int *calls) {
    ++*calls;
    return *slot;
}
static int redirect_index(int **slot, int *next, int *calls) {
    ++*calls;
    *slot = next;
    return 0;
}
int main(int argc, char **argv) {
    int *argument_count = &argc;
    *argument_count += 2;
    if (argc != 3) return 7;
    int total = 0;
    int *p = &total;
    int i = 0;
    while (i++ < 3) {
        *p += i;
        if (i == 2) continue;
        *p += 10;
    }
    if (total != 26 || i != 4) return 1;
    short narrow = 2;
    short *small = &narrow;
    *small *= 1.9;
    if (narrow != 3 || (*small = 7) != 7 || (*small)++ != 7 || narrow != 8) return 2;
    unsigned int wrap = 0xffffffffu;
    unsigned int *w = &wrap;
    if (++*w != 0 || wrap != 0) return 3;
    int deferred;
    int *d = &deferred;
    *d = 5;
    const int constant = 7;
    const int *c = &constant;
    if (deferred != 5 || *c != 7) return 4;
    int calls = 0;
    int *active = p;
    if ((*locate(&active, &calls) += 4) != 30 || calls != 1 || total != 30) return 5;
    switch (calls) {
    case 1: (*p)++; break;
    default: return 6;
    }
    do { --*p; } while (*p > 28);
    /* 有副作用的索引保持原物化路径；索引自身只求值一次。 */
    int position = 0;
    int indexed = p[position++];
    if (position != 1 || indexed != 28) return 8;
    int alternate = 50;
    int index_calls = 0;
    int redirected = active[redirect_index(&active, &alternate, &index_calls)];
    if (active != &alternate || index_calls != 1 || (redirected != 28 && redirected != 50)) return 9;
    /* volatile 修饰指针变量本身，每次访问都重新读取句柄。 */
    int *volatile watched = p;
    if (watched[0] != 28 || *watched != 28) return 10;
    watched = &alternate;
    if (*watched != 50 || *p != 28) return 15;
    /* 复杂 base 保持单次求值；整数组解引用仍作为位置，不能先复制行。 */
    int read_calls = calls;
    int complex_read = *locate(&active, &calls);
    if (calls != read_calls + 1 || complex_read != 50) return 11;
    int row_values[2] = {2, 3};
    int (*row)[2] = &row_values;
    (*row)[1] += 4;
    if (row_values[1] != 7) return 12;
    /* RHS 的读取先结束；有副作用的 base/索引仍只求值一次。 */
    *p = *p + 2;
    if (*p != 30) return 13;
    *p = 28;
    int write_calls = calls;
    *locate(&active, &calls) = 51;
    int *row_elements = row_values;
    int write_index = 0;
    row_elements[write_index++] = 9;
    if (calls != write_calls + 1 || alternate != 51 || write_index != 1 || row_values[0] != 9) return 14;
    return total != 28;
}
