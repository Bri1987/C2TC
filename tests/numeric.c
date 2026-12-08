#define WITH_UL(value) value##UL
#define HEX_FLOAT 0x1.8p+1

/* 只用截断后可表示的值，对照原生 C 转换及单次求值。 */
static int float_casts(double value) {
    signed char narrow = (signed char)-128.9;
    unsigned char zero = (unsigned char)-0.99;
    __int128 wide = (__int128)0x1p70;
    int evaluations = 0;
    int truncated = (int)(++evaluations, value);
    return narrow != -128 || zero != 0 || wide != ((__int128)1 << 70) ||
           truncated != 3 || evaluations != 1;
}

static int numbers(int a, double d, unsigned long long huge) {
    unsigned char narrow = (unsigned char)(a + 250);
    short negative = (short)-123;
    _Bool truth = (int)d;
    _Bool fraction = 0.25;
    long wide = (long)a;
    float small = (float)d;
    unsigned int wrapped = 0xffffffffU + (unsigned int)a;
    return narrow != 13 || negative != -123 || truth != 1 || fraction != 1 ||
           wide != 19L || small != 3.75f || (int)d != 3 ||
           wrapped != 18U || huge != 18446744073709551615ULL;
}
int main(void) {
    unsigned long token = WITH_UL(0x1234);
    unsigned octal = 017U;
    float exponent = 1e-3F;
    double hex_float = HEX_FLOAT;
    if (token != 4660UL || octal != 15U || exponent != 0.001F || hex_float != 3.0) return 2;
    unsigned __int128 high = ((unsigned __int128)1 << 100) + 17;
    return float_casts(3.75) || numbers(19, 3.75, 18446744073709551615ULL) ||
           (unsigned long long)(high >> 100) != 1ULL ||
           (unsigned int)high != 17U;
}
