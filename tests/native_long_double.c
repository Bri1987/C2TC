#include <stdarg.h>

typedef long double Real;
struct Pair { Real first, second; };

#ifdef C2TC_TEST_NATIVE_ABI
extern Real native_real_add(Real, Real);
extern Real native_real_total(int, ...);
extern void native_real_store(Real *, Real);
#endif

static Real add(Real left, Real right) { return left + right; }

static Real total(int count, ...) {
    va_list args;
    va_start(args, count);
    Real result = 0.0L;
    for (int i = 0; i < count; ++i) result += va_arg(args, Real);
    va_end(args);
    return result;
}

int main(int argc, char **argv) {
    (void)argv;
    /* 单独比较精度；两模型都应与当前目标的原生 long double 一致。 */
    if (argc > 1) return add(1.0L, 0x1p-60L) == 1.0L;
    Real values[2] = {1.25L, 2.5L};
    struct Pair pair = {values[0], values[1]};
    Real (*sum)(Real, Real) = add;
#ifdef C2TC_TEST_NATIVE_ABI
    /* 原生 C 单元保留 long double ABI，不能只比较转译单元内部的调用。 */
    Real exact = 0x1.000000000000001p0L;
    Real stored = 0.0L;
    native_real_store(&stored, exact);
    if (stored != exact || native_real_add(exact, 1.0L) - 1.0L != exact ||
        native_real_total(2, exact, 1.0L) - 1.0L != exact) return 2;
#endif
    return sum(pair.first, pair.second) != 3.75L ||
           total(2, values[0], values[1]) != 3.75L || (int)values[1] != 2;
}
