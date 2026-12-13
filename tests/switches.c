#include <string.h>

static int local_array(int mode) {
    switch (mode) {
    case 0:;
        char bytes[21];
        memset(bytes, 1, sizeof bytes);
        return bytes[20];
    case 1:
        memset(bytes, 2, sizeof bytes);
        return bytes[20];
    default:
        return 0;
    }
}

static int dispatch(int mode) {
    int result = 0;
    switch (mode) {
    case 0: result += 1;
        __attribute__((fallthrough));
    case 1:
    case 2: result += 2; break;
    default: result += 20;
    case 4: result += 4; break;
    case 5: { const int local = 8; result = local; break; }
    }
    return result;
}
static int shared(int mode) {
    int result = 0;
    switch (mode) {
    case 0:;
        const int base = 7;
        result = base;
    case 1: result += 1; break;
    default: result = 99;
    }
    return result;
}
static int single(int mode) {
    int result = 0;
    switch (mode) case 3: result = 7;
    return result;
}
static int range(int value) {
    switch (value) {
    case 1 ... 3: return 1;
    default: return 0;
    }
}
static int chained_labels(int value) {
    switch (value) {
    first: second: case 0: between: case 1: return 8;
    default: return 9;
    }
}
int main(void) {
    return local_array(0) != 1 || local_array(1) != 2 ||
           dispatch(0) != 3 || dispatch(1) != 2 || dispatch(2) != 2 ||
           dispatch(99) != 24 || dispatch(4) != 4 || dispatch(5) != 8 ||
           shared(0) != 8 || shared(1) != 1 || shared(9) != 99 ||
           single(3) != 7 || single(4) != 0 || range(2) != 1 || range(0) != 0 ||
           chained_labels(0) != 8 || chained_labels(1) != 8 || chained_labels(7) != 9;
}
