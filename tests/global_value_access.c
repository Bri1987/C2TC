#include <stdint.h>

static uint32_t left = 5, right = 11;
static uint32_t *selected = &left;
static uint32_t values[4] = {0, 1, 2, 3};
static unsigned index_calls, count;

static unsigned index_once(void) {
    ++index_calls;
    return values[0];
}

static void retarget(uint32_t **slot) {
    *slot = &right;
    values[0] = 1;
}

static unsigned jump(int early) {
    if (early) return count;
    unsigned i = 0;
again:
    ++count;
    if (++i < 3) goto again;
    return count;
}

static unsigned tick(void) {
    static unsigned value = 2 + 3;
    return value++;
}

static double fraction(void) {
    static double value = -1.25;
    value += 0.5;
    return value;
}

int main(void) {
    uint32_t *alias = &values[1];
    uint32_t **slot = &selected;
    uint32_t *before = selected;
    for (unsigned i = 0; i < 3; ++i) {
        ++*selected;
        values[index_once()] += 2;
        if (i == 0) retarget(slot);
    }
    if (before != &left || left != 6 || right != 13 || index_calls != 3)
        return 1;
    if (values[0] != 1 || *alias != 5) return 2;
    if (selected[0] != 13 || selected[0] != *selected) return 5;
    *selected = 20;
    uint32_t updated = (*selected += 2, *slot = &left, *selected += 4);
    if (right != 22 || updated != 10 || *selected != 10) return 6;
    unsigned old = values[index_once()]++;
    unsigned now = ++values[1];
    unsigned assigned = (values[index_once()] = 9);
    if (old != 5 || now != 7 || assigned != 9 || *alias != 9 || index_calls != 5)
        return 3;
    if (jump(1) != 0 || jump(0) != 3 || jump(1) != 3) return 4;
    values[2] = values[0] + 17;
    if (values[2] != 18) return 7;
    return tick() != 5 || tick() != 6 || fraction() != -0.75 || fraction() != -0.25;
}
