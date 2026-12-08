static int prefixes;
static int count(int mode) {
    int value = 4, round = 0, total = 0;
    int *alias = &value;
    if (mode) goto again;
    ++prefixes;
    ++*alias;
again:
    total += *alias;
    if (++round < 3) goto again;
    return total;
}
static int transfers(int mode) {
    int round = 0, total = 0;
    while (round < 3) {
        int value = 0;
again:
        ++value;
        if (value < 2) goto again;
        ++round;
        if (mode == 1) break;
        if (mode == 2) continue;
        total += value;
    }
    return total + round * 10;
}

static int multi_label(void) {
    int x = ++prefixes;
    int sum = 0;
first:
    sum += x;
second:;
    int value = ++x;
    if (x < 4) goto first;
    if (x == 4) goto second;
    goto done;
done:
    return sum + value;
}

int main(void) {
    if (count(0) != 15 || prefixes != 1) return 1;
    if (count(1) != 12 || prefixes != 1) return 2;
    if (transfers(0) != 36 || transfers(1) != 10 || transfers(2) != 30) return 3;
    prefixes = 0;
    if (multi_label() != 11 || prefixes != 1) return 4;
    return 0;
}
