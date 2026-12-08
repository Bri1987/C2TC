#include <math.h>

double f1(double value) { return fabs(value); }
float f2(float value) { return fabsf(value); }
long double f3(long double value) { return fabsl(value); }

/* Match the calls produced by the platform's isnan/isinf macros. */
#if defined(__APPLE__)
int f4(float value) { return __inline_isnanf(value); }
int f5(double value) { return __inline_isnand(value); }
int f6(long double value) { return __inline_isnanl(value); }
int f7(float value) { return __inline_isinff(value); }
int f8(double value) { return __inline_isinfd(value); }
int f9(long double value) { return __inline_isinfl(value); }
#else
int f4(float value) { return __builtin_isnan(value); }
int f5(double value) { return __builtin_isnan(value); }
int f6(long double value) { return __builtin_isnan(value); }
int f7(float value) { return __builtin_isinf_sign(value); }
int f8(double value) { return __builtin_isinf_sign(value); }
int f9(long double value) { return __builtin_isinf_sign(value); }
#endif

int f10(float value) { return __builtin_isinf(value); }
int f11(double value) { return __builtin_isinf(value); }
int f12(long double value) { return __builtin_isinf(value); }

int f13(float value) { return __builtin_isfinite(value); }
int f14(double value) { return __builtin_isfinite(value); }
int f15(long double value) { return __builtin_isfinite(value); }
int f16(float value) { return __builtin_signbit(value); }
int f17(double value) { return __builtin_signbit(value); }
int f18(long double value) { return __builtin_signbit(value); }
int f19(float value) { return __builtin_isnormal(value); }
int f20(double value) { return __builtin_isnormal(value); }
int f21(long double value) { return __builtin_isnormal(value); }

int f28(int nan, int inf, int normal, int subnormal, int zero, float value) {
    return __builtin_fpclassify(nan, inf, normal, subnormal, zero, value);
}
int f29(int nan, int inf, int normal, int subnormal, int zero, double value) {
    return __builtin_fpclassify(nan, inf, normal, subnormal, zero, value);
}
int f30(int nan, int inf, int normal, int subnormal, int zero, long double value) {
    return __builtin_fpclassify(nan, inf, normal, subnormal, zero, value);
}

#ifndef __cplusplus
#include <complex.h>
double f22(double _Complex value) { return creal(value); }
float f23(float _Complex value) { return crealf(value); }
long double f24(long double _Complex value) { return creall(value); }
double f25(double _Complex value) { return cimag(value); }
float f26(float _Complex value) { return cimagf(value); }
long double f27(long double _Complex value) { return cimagl(value); }
#endif

double f31(double value, int *exponent) { return frexp(value, exponent); }
double f32(double value, double *integral) { return modf(value, integral); }
