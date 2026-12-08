#include <limits.h>
#include <stdlib.h>
#if defined(__linux__)
#include <byteswap.h>
#endif

static float constant_inf = __builtin_inff();
static float constant_nan = __builtin_nanf("");
static int constant_zeros = __builtin_ctz(8u);
static int constant_ones = __builtin_popcount(0x101u);
static void (*global_stop)(void) = abort;

int main(int argc, char **argv) {
    (void)argv;
    if (argc == 2) __builtin_abort();
    if (argc == 3) abort();
    if (argc == 4) { void (*stop)(void) = abort; stop(); }
    if (argc == 5) { long *out = NULL; return __builtin_mul_overflow(1L, 2L, out); }
    if (argc == 6) { char source = 1; __builtin_memcpy(NULL, &source, 1); return 99; }
    if (argc == 7) {
        long *out = malloc(sizeof(long)); free(out);
        return __builtin_mul_overflow(1L, 2L, out);
    }
    if (argc == 8) { char source[3] = {1, 2, 3}, dest[2]; __builtin_memcpy(dest, source, 3); return 99; }
    if (argc == 9) {
        char *tag = malloc(1); *tag = 0; free(tag);
        float nan = __builtin_nanf(tag); return nan == nan;
    }
    if (argc == 10) {
        unsigned *value = malloc(sizeof(unsigned)); free(value);
        return __builtin_ctz(*value);
    }
    void (*stop)(void) = abort;
    if (!stop || stop != global_stop) return 17;
    if (!(constant_inf > 0) || constant_nan == constant_nan ||
        constant_zeros != 3 || constant_ones != 2) return 15;
    int count = 0;
    if (__builtin_ctz((++count, 8u)) != 3 || count != 1) return 1;
    if (__builtin_clz(1u) != (int)(sizeof(unsigned) * CHAR_BIT - 1)) return 2;
    if (__builtin_ctzl(16ul) != 4 || __builtin_popcountl(0x101ul) != 2) return 3;
    if (__builtin_clzl(1ul) != (int)(sizeof(long) * CHAR_BIT - 1)) return 4;
    int value = 3, *pointer = &value;
    if (__builtin_expect((*pointer)++, 3L) != 3 || value != 4) return 5;
    if (__builtin_bswap16(0x1234) != 0x3412 ||
        __builtin_bswap32(0x12345678u) != 0x78563412u ||
        __builtin_bswap64(0x0123456789abcdefull) != 0xefcdab8967452301ull) return 6;
#if defined(__linux__)
    if (bswap_16(0x1234) != 0x3412 || bswap_32(0x12345678u) != 0x78563412u ||
        bswap_64(0x0123456789abcdefull) != 0xefcdab8967452301ull) return 7;
    /* 内联规则不能用自己的 value 临时量遮蔽这里的实参。 */
    if (bswap_32((unsigned)value) != 0x04000000u) return 16;
#endif
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#endif
    float inf = __builtin_inff();
    char tag[] = "0x123";
    float nan = __builtin_nanf(tag);
    if (!(inf > 0) || 1.0f / inf != 0.0f || nan == nan) return 8;
    unsigned payload = 0;
    __builtin_memcpy(&payload, &nan, sizeof(payload));
    if ((payload & 0x003fffffu) != 0x123u) return 9;
    long product = 0;
    if (__builtin_mul_overflow(3L, 7L, &product) || product != 21) return 10;
    if (!__builtin_mul_overflow(LONG_MAX, 2L, &product) || product != -2) return 11;
    long long wide = 0;
    if (!__builtin_mul_overflow(LLONG_MIN, -1LL, &wide) || wide != LLONG_MIN) return 12;
    size_t size = 0;
    if (__builtin_add_overflow((size_t)7, (size_t)9, &size) || size != 16) return 15;
    if (!__builtin_add_overflow((size_t)-1, (size_t)1, &size) || size != 0) return 16;
    if (!__builtin_mul_overflow((size_t)-1, (size_t)2, &size) || size != (size_t)-2) return 17;
    if (__builtin_mul_overflow(6, 7, &size) || size != 42) return 18;
    if (!__builtin_mul_overflow(-2, 3, &size) || size != (size_t)-6) return 19;
    char source[4] = {1, 2, 3, 4}, dest[4] = {0};
    if (__builtin_memcpy(dest, source, 4) != dest || dest[3] != 4) return 13;
    if (__builtin_memcpy(dest, source, 0) != dest) return 14;
    return 0;
}
