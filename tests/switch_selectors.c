static int calls;
static int pick(int value) { ++calls; return value; }
static int plain(int mode) {
    int result = 0;
    switch (mode) { case 0: result += 1; case 1: result += 2; break; default: result = 20; }
    return result;
}
static int once(void) {
    int selector = 0, result = 0;
    switch (selector++) { case 0: selector += 2; result = selector; break; default: return -10; }
    switch (pick(selector)) { case 3: result += 10; break; default: return -20; }
    return result;
}
static int shadow(int mode) {
    int value = 7, result = 0;
    switch (value) {
    case 7:;
        int value = 100;
        result = value;
    case 8: result += mode; break;
    default: result = -1;
    }
    return result;
}
static int hoisted(int mode) {
    int number = 7, result = 0;
    switch (mode) {
    case 0:;
        int *items[1] = {&number};
        result = *items[0];
    case 1: result += 3; break;
    default: result = -1;
    }
    return result;
}
static int guarded(int *value) {
    switch (*value) { case 7: return 1; default: return 0; }
}
static int indexed(int *values, unsigned long index) {
    switch (values[index++]) {
    case 7:
        ++index;
        return (int)index;
    default:
        ++index;
        return 0;
    }
}
static int checked_step(int *step) {
    int total = 0;
    for (*step = 0; *step < 3; ++*step) {
        switch (*step) { case 0: continue; default: total += *step; break; }
    }
    return total;
}
static int labeled(int mode) {
    int index = 0, total = 0;
    while (index < 3) {
repeat:
        ++index;
        switch (index) { case 1: continue; default: total += index; break; }
after:
        total += 100;
        if (mode && index == 2) goto repeat;
    }
    return total;
}
static int boxed_array(void) {
    unsigned char header[] = {7, 9};
    unsigned char *first = &header[0];
    *first = 8;
    switch (header[0]) {
    case 8: return header[1];
    default: return 0;
    }
}
int main(void) {
    int value = 7;
    if (plain(0) != 3 || plain(1) != 2 || plain(2) != 20 || once() != 13 || calls != 1) return 1;
    if (shadow(4) != 104 || hoisted(0) != 10 || guarded(&value) != 1 ||
        indexed(&value, 0) != 2) return 2;
    int step = 0;
    if (boxed_array() != 9 || checked_step(&step) != 3 || step != 3 || labeled(1) != 205) return 3;
    return 0;
}
