/* 对应上游 e47d36f2，覆盖多字段记录的嵌套字段和数组元素投影。 */
struct Inner { int a, b; };
struct Many {
    int f, a, b, e;
    struct Inner inner;
    int g;
    int slots[2];
};

int main(void) {
    struct Many value = {0};
    int *fields[] = {&value.a, &value.b, &value.inner.a, &value.inner.b,
                    &value.e, &value.f, &value.g, &value.slots[0], &value.slots[1]};
    for (int i = 0; i < 9; ++i) *fields[i] = i + 1;
    for (int i = 0; i < 9; ++i) if (*fields[i] != i + 1) return 1;
    return value.a != 1 || value.b != 2 || value.inner.a != 3 ||
           value.inner.b != 4 || value.e != 5 || value.f != 6 ||
           value.g != 7 || value.slots[0] != 8 || value.slots[1] != 9;
}
