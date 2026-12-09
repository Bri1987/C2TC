typedef int (*Unary)(int);
typedef int (*Zero)(void);
typedef int (*Reader)(const int *);

#ifdef __clang__
#define NOESCAPE __attribute__((noescape))
#else
#define NOESCAPE
#endif
static int read_value(NOESCAPE const int *value) { return *value; }

static int inc(int x) { return x + 1; }
static int twice(int x) { return x * 2; }
static int seven(void) { return 7; }
static int apply(Unary f, int x) { return f(x); }
static Unary choose(int which) { return which ? twice : inc; }
static Unary once(Unary f, int *calls) { ++*calls; return f; }
static int call_with_update(Unary f, int *value) { return f((*value)++); }
static int call_forward(Unary f, int value) {
    if (f(value) > 0) goto done;
    return 0;
done:
    return f(value + 1);
}

int main(void) {
    Unary f = inc;
    Unary copy = f;
    Unary empty = 0;
    if (empty || !f || f != copy || f == empty) return 1;
    if (f(3) != 4 || (*f)(4) != 5 || (&*f)(5) != 6) return 2;
    f = twice;
    if (copy(4) != 5 || f(4) != 8) return 3;
    Unary table[3] = {copy, twice, choose(0)};
    if (table[0](2) != 3 || table[1](3) != 6 || table[2](4) != 5) return 4;
    Unary *slot = &f;
    *slot = inc;
    if ((*slot)(8) != 9 || f(8) != 9) return 5;
    int (*invoke)(Unary, int) = apply;
    if (invoke(f, 9) != 10 || apply(choose(1), 6) != 12) return 6;
    int calls = 0;
    if (once(f, &calls)(10) != 11 || calls != 1) return 7;
    int updated = 4;
    if (call_with_update(inc, &updated) != 5 || updated != 5 ||
        call_forward(inc, 2) != 4 || call_forward(inc, -2) != 0) return 8;
    Reader load = read_value;
    if (load(&updated) != 5) return 9;
    Zero z = seven;
    return z() != 7;
}
