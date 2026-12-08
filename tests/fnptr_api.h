#ifndef FN_POINTER_API_H
#define FN_POINTER_API_H
typedef double (*ApiMath)(double);
ApiMath get_native_math(void);
double call_math(ApiMath function, double value);
#endif
