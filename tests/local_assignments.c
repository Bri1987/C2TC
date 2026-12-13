struct Link { int *value; };
static int *identity(int *value) { return value; }

struct Numbers { int items[3]; };

static void product(int *a, int *b, int *out) {
    *out = *a * *b;
}

static int power(struct Numbers *values, int exponent) {
    int *a = &values->items[0], *b = &values->items[1];
    int *n = &values->items[2], *tmp;
    while (exponent) {
        if (exponent & 1)
            product(a, n, b), tmp = a, a = b, b = tmp;
        if ((exponent >>= 1))
            product(n, n, b), tmp = n, n = b, b = tmp;
    }
    return *a;
}

int main(void) {
    struct Numbers values = {{1, 0, 3}};
    if (power(&values, 4) != 81) return 6;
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
