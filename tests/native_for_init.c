static int starts;
static int start(void) { ++starts; return 1; }
enum Phase { PHASE_READY = 3 };

int main(void) {
    int total = 0;
    typedef int Index;
    for (Index left = start(), right = left + 3; left < right; ++left) {
        if (left == 2) continue;
        total += left;
    }
    int index;
    float scale;
    _Bool ready;
    const int unused;
    if (sizeof(unused) != sizeof(int)) return 2;
    enum Phase phase;
    scale = 1.5f;
    ready = scale > 0;
    phase = PHASE_READY;
    if (!ready || phase != PHASE_READY) return 2;
    for (enum Phase next;;) {
        next = phase;
        if (next != PHASE_READY) return 3;
        break;
    }
    for (volatile int observed;;) {
        observed = 2;
        if (observed != 2) return 4;
        break;
    }
    for (index = 0; index < 2; ++index) total += 10;
    for (int initialized = {2}; initialized < 4; ++initialized) total += initialized;
    for (int defaulted;;) {
        defaulted = 1;
        total += defaulted;
        break;
    }
    int values[3] = {2, 3, 4};
    int *cursor = values;
    for (int checked = 0; cursor != values + 3; ++checked, ++cursor)
        total += *cursor + checked;
    for (int boxed = 5;;) {
        int *alias = &boxed;
        *alias += 2;
        total += boxed;
        break;
    }
    return total != 49 || starts != 1 || index != 2;
}
