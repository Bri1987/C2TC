typedef int (*Hook)(const int *);
struct Hooks {
    int *data;
    volatile int mask;
    Hook volatile callback;
};

static int plus_two(const int *value) { return *value + 2; }

static void initialize(struct Hooks *hooks) {
    hooks->mask = 1;
    hooks->callback = plus_two;
}

static int invoke(struct Hooks *hooks) {
    Hook callback = hooks->callback;
    if (hooks->mask++ != 1) return -1;
    if ((hooks->mask += 2) != 4) return -2;
    return callback(hooks->data);
}

int main(void) {
    int value = 40;
    struct Hooks state = { .data = &value };
    initialize(&state);
    return invoke(&state) != 42 || state.mask != 4;
}
