typedef int (*Unary)(int);

static int inc(int value) { return value + 1; }
static int twice(int value) { return value * 2; }
static int apply(Unary function, int value) { return function(value); }
static Unary choose(int mode) { return mode ? twice : inc; }

int main(void) {
    int (*function)(int) = inc;
    Unary copy = function;
    function = twice;
    if (copy(41) != 42 || function(21) != 42) return 1;
    return apply(choose(0), 41) != 42;
}
