struct Pair { int x; int y; };
int main(void) {
    struct Pair *p = 0, *first = 0;
    int count = 0, iterations = 0;
    while ((p = &(struct Pair){++count, 7})->x < 4) {
        if (!first) first = p;
        if (first != p || first->x != count || p->y != 7) return 1;
        p->y = 90;
        ++iterations;
    }
    if (iterations != 3 || count != 4) return 2;
    int *q = 0;
    count = 0;
    for (int i = 0; i < 3 && (q = &(int){++count}); ++i) {
        if (*q != i + 1) return 3;
        *q = 90;
    }
    if (count != 3) return 4;
    if ((q = &(int){4})) { *q += 3; if (*q != 7) return 5; }
    count = 0;
    int result = 0 ? *(int[]){++count} : 8;
    if (count != 0 || result != 8) return 6;
    int loops = 0;
    do { ++loops; } while (*(int[]){loops < 2});
    if (loops != 2) return 7;
    switch (*(int[]){3}) {
    case 3: { int *live = (int[]){5}; if (*live != 5) return 8; break; }
    default: return 9;
    }
    return 0;
}
