#include <stdarg.h>
typedef void (*Update)(int *, int);
typedef int *(*Locate)(int **);
typedef int (*Unary)(int);

static void add(int *value, int amount) { *value += amount; }
static int *locate(int **slot) { return *slot; }
static int inc(int x) { return x + 1; }
static void *identity(void *value) { return value; }
typedef struct Pair { int left, right; } Pair;
typedef Pair (*MakePair)(int);
static Pair make_pair(int value) { Pair pair = {value, value + 2}; return pair; }
static MakePair select_pair(MakePair function, int *calls) { ++*calls; return function; }
static Locate select_locate(Locate function, int *calls) { ++*calls; return function; }
static double half_more(double value) { return value + 0.5; }
static double (*select_float(int *calls))(double) { ++*calls; return half_more; }
static Update select_update(Update function, int *calls) { ++*calls; return function; }
static int read_aliases(int *left, int *right) { return *left + *right; }
static int call_twice(int (*left)(int), int (*right)(int), int value) {
    return left(value) + right(value);
}
static int read_rows(int (*left)[2], int (*right)[2]) {
    return (*left)[0] + (*right)[1];
}
static int read_variadic_aliases(int *left, int *right, ...) {
    va_list arguments;
    va_start(arguments, right);
    int extra = va_arg(arguments, int);
    va_end(arguments);
    return *left + *right + extra;
}

int main(void) {
    int value = 3;
    int *p = &value;
    Update change = add;
    change(p, 4);
    Locate get = locate;
    int *alias = get(&p);
    if (*alias != 7) return 1;
    change(alias, 2);
    if (value != 9) return 2;
    void *(*echo)(void *) = identity;
    int *back = echo(p);
    if (*back != 9 || back != p) return 3;
    Unary f = inc;
    /* TrustC 禁止不同签名之间的函数指针转换（Manual 第 9 节）；不迁移类型双关。 */
    if (f(8) != 9) return 5;
    /* 不同返回类型的被调函数均只求值一次，直接调用的别名实参也保留顺序。 */
    int calls = 0;
    int *again = select_locate(get, &calls)(&p);
    Pair pair = select_pair(make_pair, &calls)(6);
    double real = select_float(&calls)(2.0);
    select_update(change, &calls)(again, 1);
    if (calls != 4 || again != p || pair.left != 6 || pair.right != 8 ||
        real != 2.5 || value != 10 || read_aliases(p, p) != 20 ||
        read_variadic_aliases(p, p, 3) != 23) return 6;
    if (call_twice(f, f, 4) != 10) return 7;
    int row_values[2] = {2, 3};
    int (*row)[2] = &row_values;
    if (read_rows(row, row) != 5) return 8;
    (void)f;
    return 0;
}
