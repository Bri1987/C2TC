struct Link { int *value; };
static int *identity(int *value) { return value; }

int main(void) {
    int x = 1, y = 2;
    int *p = &x, *q = p;
    p = &y;
    if (*p != 2 || *q != 1) return 1;
    p = p;
    if (*p != 2) return 2;
    p = q;
    if (*p != 1) return 3;
    (p) = &y;
    ((p = &x));
    (void)(p = &y);
    p = identity(p);
    if (*p != 2 || *q != 1) return 4;
    void *erased = &x;
    erased = &y;
    erased = erased;
    if (*(int *)erased != 2) return 5;
    struct Link first = {&x}, second = {&y};
    first = second;
    first = first;
    return *first.value != 2 || *second.value != 2 || *q != 1;
}
