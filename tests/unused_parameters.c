#define UNUSED __attribute__((unused))

typedef int (*Callback)(int, void *);

static int scalar(int value, int unused_value UNUSED) {
    return value;
}

static int callback(int value, void *context __attribute__((unused))) {
    return value + 1;
}

static int prefix(__attribute__((unused)) const int *ignored) {
    return 3;
}

static int managed(int __attribute__((unused)) value) {
    int *pointer = &value;
    *pointer += 2;
    return value;
}

static inline __attribute__((always_inline))
int rebuilt(int value, __attribute__((unused)) const int *ignored) {
    int *pointer = &value;
    return *pointer + 4;
}

int main(void) {
    int value = 35;
    int evaluations = 0;
    Callback call = callback;
    int *unused_local UNUSED = (++evaluations, &value);
    return scalar(value, ++evaluations) + call(0, &value) + prefix(&value) +
           managed(0) + rebuilt(0, &value) != 45 || evaluations != 2;
}
