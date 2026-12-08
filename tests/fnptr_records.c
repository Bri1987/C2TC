struct Callbacks { int (*first)(int); int (*second)(int); };
static int inc(int value) { return value + 1; }
static int twice(int value) { return value * 2; }
static int (*global)(int) = inc;
static struct Callbacks make(void) {
    struct Callbacks result = {inc, twice};
    return result;
}

typedef struct { int *value; } Box;
typedef int (*Reader)(const Box *);

static int read_box(const Box *box) { return *box->value; }

int main(void) {
    struct Callbacks values[2] = {make(), make()};
    struct Callbacks copy = values[0];
    void *opaque = &values[1];
    struct Callbacks *restored = opaque;
    if (copy.first(3) != 4 || copy.second(3) != 6 || restored->first(8) != 9) return 1;
    global = twice;
    int number = 42;
    Box box = {&number};
    Reader read = read_box;
    return global(5) != 10 || read(&box) != 42;
}
