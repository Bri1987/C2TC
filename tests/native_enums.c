#include <limits.h>
#include <stdarg.h>

enum Signed { SIGNED_MIN = INT_MIN, SIGNED_MAX = INT_MAX };
enum Unsigned { UNSIGNED_ZERO, UNSIGNED_MAX = UINT_MAX };
enum SignedWide { SIGNED_WIDE_MIN = LLONG_MIN, SIGNED_WIDE_MAX = LLONG_MAX };
enum UnsignedWide { UNSIGNED_WIDE_ZERO, UNSIGNED_WIDE_MAX = ULLONG_MAX };
struct EnumDefaults { enum Signed values[3]; };
struct EnumFields { enum Signed value; enum Unsigned tag; };
static enum Signed defaults[3];

static enum Signed next(enum Signed value) { return (enum Signed)(value + 1); }
static enum Signed choose_signed(int take, enum Signed left, enum Signed right) {
    return take ? left : right;
}
static enum Signed sequence_signed(enum Signed left, enum Signed right) {
    return (left = right, left);
}
static enum Signed enum_forward(enum Signed value) {
    if (value) goto end;
    value = SIGNED_MAX;
end:
    return value;
}
static int promoted(int marker, ...) {
    va_list args;
    va_start(args, marker);
    if (va_arg(args, int) != -3 || va_arg(args, unsigned int) != UINT_MAX)
        return 1;
    if (va_arg(args, enum SignedWide) != LLONG_MIN ||
        va_arg(args, enum UnsignedWide) != ULLONG_MAX)
        return 2;
    va_end(args);
    return 0;
}

int main(void) {
    if (choose_signed(1, SIGNED_MIN, SIGNED_MAX) != SIGNED_MIN ||
        choose_signed(0, SIGNED_MIN, SIGNED_MAX) != SIGNED_MAX ||
        sequence_signed(SIGNED_MIN, SIGNED_MAX) != SIGNED_MAX ||
        enum_forward((enum Signed)0) != SIGNED_MAX ||
        enum_forward((enum Signed)-3) != -3) return 12;
    struct EnumDefaults aggregate = {0};
    if (defaults[2] != 0 || aggregate.values[2] != 0) return 1;
    enum Signed value = (enum Signed)-3;
    enum Signed *pointer = &value;
    if ((*pointer)++ != -3 || --*pointer != -3) return 2;
    if (++*pointer != -2 || (*pointer)-- != -2 || value != -3) return 3;
    enum Unsigned high = UNSIGNED_MAX;
    enum Unsigned *unsigned_pointer = &high;
    if ((*unsigned_pointer)++ != UINT_MAX || high != 0) return 4;
    if (--*unsigned_pointer != UINT_MAX) return 5;
    if ((enum Signed)-2147483648.0 != SIGNED_MIN ||
        (enum Signed)2147483647.0 != SIGNED_MAX ||
        (enum Signed)-2.8 != -2 ||
        (enum Unsigned)4294967295.0 != UNSIGNED_MAX) return 6;
    enum SignedWide low_wide = SIGNED_WIDE_MIN;
    enum UnsignedWide high_wide = UNSIGNED_WIDE_MAX;
    if ((long long)low_wide != LLONG_MIN ||
        (unsigned long long)high_wide != ULLONG_MAX) return 7;
    if (promoted(0, value, high, low_wide, high_wide)) return 8;
    enum Signed (*function)(enum Signed) = next;
    /* TrustC 禁止不同签名之间的函数指针转换（Manual 第 9 节）。 */
    if (function((enum Signed)-3) != -2) return 9;
    int *integer_pointer = (int *)pointer;
    *integer_pointer = -7;
    pointer = (enum Signed *)integer_pointer;
    if (*pointer != -7) return 10;
    struct EnumFields fields = {(enum Signed)-3, UNSIGNED_MAX};
    int *field_pointer = (int *)&fields.value;
    *field_pointer = -8;
    if (fields.value != -8 || *(enum Signed *)field_pointer != -8) return 11;
    unsigned int *tag_pointer = (unsigned int *)&fields.tag;
    *tag_pointer = 17;
    return fields.tag != 17;
}
