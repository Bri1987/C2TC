#include "fnptr_api.h"
#include <math.h>
ApiMath get_native_math(void) { return cos; }
double call_math(ApiMath function, double value) { return function(value); }
