#include "fnptr_api.h"
int main(void) {
    ApiMath function = get_native_math();
    return function(0.0) != 1.0 || call_math(function, 0.0) != 1.0;
}
