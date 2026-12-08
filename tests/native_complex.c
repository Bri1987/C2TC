#include <complex.h>

static double real_at(const double _Complex *value) {
    return creal(*value);
}

int main(void) {
    double _Complex value = 1.0 + 2.0 * I;
    float _Complex single = 3.0f - 4.0f * I;
    long double _Complex extended = -5.0L + 6.0L * I;
    return real_at(&value) != 1.0 || cimag(value) != 2.0 ||
           crealf(single) != 3.0f || cimagf(single) != -4.0f ||
           creall(extended) != -5.0L || cimagl(extended) != 6.0L;
}
