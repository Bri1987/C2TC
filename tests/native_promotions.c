#include <limits.h>

static long long add(long long a, long long b) { return a + b; }

int main(void) {
    signed char small_signed = -3;
    unsigned char small_unsigned = 255;
    unsigned short small_short = 65535;
    int promoted_signed = small_signed;
    int promoted_unsigned = small_unsigned;
    int promoted_short = small_short;
    unsigned int high = UINT_MAX;
    long long wide = high;
    float small_float = 1.5f;
    double promoted_float = small_float;
    typedef int Count;
    Count count = 7;
    int alias = count;
    int addition = small_signed + small_unsigned;
    long long total = add(small_signed, high);
    unsigned char narrowed = (unsigned char)promoted_short;
    int truncated = (int)3.75;
    unsigned int changed_sign = small_signed;
    return promoted_signed != -3 || promoted_unsigned != 255 ||
           promoted_short != 65535 || wide != 4294967295LL ||
           promoted_float != 1.5 || alias != 7 || addition != 252 ||
           total != 4294967292LL || narrowed != 255 || truncated != 3 ||
           changed_sign != UINT_MAX - 2;
}
