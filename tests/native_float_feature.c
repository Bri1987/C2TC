#define __STDC_WANT_IEC_60559_TYPES_EXT__
#include <math.h>

int main(void) {
    volatile double value = -3.0;
    volatile float zero = -0.0f;
    volatile long double infinity = INFINITY;
    volatile float subnormal = 0x1p-149f;
    int calls = 0;
    return fabs(value) != 3.0 || fpclassify(value) != FP_NORMAL ||
           fpclassify(zero) != FP_ZERO || fpclassify(infinity) != FP_INFINITE ||
           fpclassify(subnormal) != FP_SUBNORMAL ||
           fpclassify((++calls, NAN)) != FP_NAN || calls != 1;
}
