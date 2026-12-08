static int find(int limit) {
    for (int i = 0; i < limit; ++i)
        if (i == 3) return i;
    return -1;
}
static int truthy(double value) {
    if (value) return 1;
    else return 0;
}
int main(void) {
    int total = 0;
    for (int i = 0; i < 6; ++i) {
        if (i == 1) continue;
        if (i == 5) break;
        total += i;
    }
    int i = 0;
    while (i < 4) {
        ++i;
        if (i == 2) continue;
        total += i;
    }
    int j = 0;
    do {
        ++j;
        if (j < 3) continue;
        total += j;
    } while (j < 4);
    for (int outer = 0; outer < 3; outer++) {
        for (int inner = 0; inner < 3; ++inner) {
            if (inner == 1) break;
            total += 10;
        }
        if (outer == 1) continue;
        total += 1;
    }
    int k = 3;
    while (k--) {
        if (k == 1) continue;
        total += k;
    }
    int a = 0;
    for (; a < 4; a++) {
        if (a < 2) continue;
        total += a;
    }
    int forever = 0;
    for (;;) {
        if (forever == 2) break;
        ++forever;
    }
    return total != 63 || i != 4 || j != 4 || k != -1 || a != 4 ||
           forever != 2 || find(5) != 3 || find(2) != -1 ||
           truthy(0.25) != 1 || truthy(0.0) != 0;
}
