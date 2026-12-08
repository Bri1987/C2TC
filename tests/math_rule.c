#include <math.h>
int main(void) {
    /* 原生标量调用仍须保持实参单次求值，且不依赖逐 API 规则。 */
    double value = 2.5;
    if (round(value++) != 3.0 || value != 3.5 || sin(0.0) != 0.0) return 1;
    double x = cos(0.0);
    double y = cos(0.0);
    if ((x + y) != 2.0) return 2;
    double infinity = HUGE_VAL;
    double nan = infinity - infinity;
    if (!isnan((float)nan) || !isnan(nan) || !isnan((long double)nan) || isnan(1.0)) return 3;
    if (!isinf((float)infinity) || !isinf(-infinity) || !isinf((long double)infinity) || isinf(nan)) return 4;
    if (!isfinite(1.0f) || !isfinite(1.0L) || isfinite(infinity) || isfinite(nan)) return 5;
    if (!signbit(-0.0f) || !signbit(-0.0) || !signbit(-0.0L) || signbit(0.0)) return 6;
    if (!isnormal(1.0f) || !isnormal(1.0) || !isnormal(1.0L) || isnormal(0.0)) return 7;
    if (isinf(value++) || value != 4.5) return 8;
    return 0;
}
