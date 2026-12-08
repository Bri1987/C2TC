static int persistent_values[2] = {13, 17};
static int *persistent_pointer = persistent_values;
static int sum(const int values[], int count) {
    int total = 0;
    for (int i = 0; i < count; ++i) total += values[i];
    return total;
}
int main(void) {
    int values[4] = {1, 2, 3, 4};
    int *p = values;
    p[1] += 5;
    if (values[1] != 7 || sum(values, 4) != 15) return 1;
    int *end = &values[4];
    int *last = end - 1;
    if (*last != 4 || end - p != 4 || *(p + 2) != 3) return 2;
    int *aliases[3] = {p, last};
    if (*aliases[0] != 1 || *aliases[1] != 4 || aliases[2] != 0) return 3;
    aliases[1] = p;
    *aliases[1] = 11;
    if (values[0] != 11 || *aliases[0] != 11) return 4;
    char text[5] = "abc";
    char *letters = text;
    letters[1] = 'z';
    if (text[1] != 'z' || letters[3] != 0 || sizeof(text) != 5) return 5;
    /* 局部 Ptr 按偏移就地访问；负索引相对于当前位置，前后缀与复合结果一致。 */
    int *middle = p + 2;
    int index = -1;
    int before = middle[index]++;
    int after = (middle[index] += 2);
    --middle[index];
    if (before != 7 || after != 10 || middle[-1] != 9 || values[1] != 9) return 6;
    /* char 沿用实际类型映射，源数组仍保留数组的位置表示。 */
    char letter_before = letters[0]++;
    char letter_after = (letters[0] += 2);
    --letters[0];
    int plain[2] = {20, 30};
    plain[1] += 4;
    if (letter_before != 'a' || letter_after != 'd' || text[0] != 'c' || plain[1] != 34) return 7;
    /* 指针槽和全局仍走原 Place 路径。 */
    int *active = p;
    int **slot = &active;
    int slot_before = (*slot)[1]++;
    persistent_pointer[0] += 2;
    if (slot_before != 9 || values[1] != 10 || persistent_pointer[0] != 15 || persistent_values[1] != 17) return 8;
    /* 立即访问借用数组中的 Ptr；保存指针值时仍须复制，重设数组元素不影响副本。 */
    int *saved = aliases[0];
    aliases[0] = last;
    int alias_before = (*aliases[0])++;
    int alias_after = (*aliases[0] += 2);
    --*aliases[0];
    aliases[0][0] += 3;
    if (alias_before != 4 || alias_after != 7 || *aliases[0] != 9 || *saved != 11) return 9;
    int alias_index = 0;
    *aliases[alias_index++] += 2;
    if (alias_index != 1 || *aliases[0] != 11 || aliases[2] != 0) return 10;
    const int *const read_aliases[1] = {saved};
    if (*read_aliases[0] != 11) return 11;
    return 0;
}
