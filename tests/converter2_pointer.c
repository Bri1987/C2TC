static int bump(int *p, int n) {
    *p += n;
    return (*p)++;
}

static int parameter(int value) {
    int *p = &value;
    *p += 4;
    return value;
}

static int *select_value(int flag, int *left, int *right) {
    return flag ? left : right;
}

static short *pick(short *value, int *calls) {
    ++*calls;
    return value;
}

int main(void) {
    int x = 2, y = 9;
    int *p = &x, *q = &y, *r = p;
    if (bump(p, 3) != 5 || x != 6) return 1;
    int **slot = &p;
    *slot = q;
    *p = *q + 1;
    if (y != 10 || x != 6) return 2;
    r = (p = q);
    if (r != q || p != q || *r != 10) return 3;
    int *empty = 0;
    if ((empty && bump(&x, 1)) || empty != 0 || !p) return 4;
    (void)select_value(1, &x, &y);
    for (int i = 0, *local = &x; local && i < 2; ++i) {
        ++*local;
    }
    short small = 2;
    int calls = 0;
    *pick(&small, &calls) += 1.9;
    return x != 8 || parameter(3) != 7 || small != 3 || calls != 1;
}
