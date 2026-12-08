#include <stdint.h>
#include <stdarg.h>
#include <string.h>

typedef uint32_t Word;
typedef Word (*Update)(Word *, Word);
typedef char (*Character)(char);
static Word zero;

struct Widths {
    int8_t s8; uint8_t u8;
    int16_t s16; uint16_t u16;
    int32_t s32; uint32_t u32;
    int64_t s64; uint64_t u64;
};

/* 未装箱别名与安全 Ptr 回调复用同一原生算术类型。 */
static Word update(Word *state, Word input) {
    ++*state;
    Word previous = (*state)++;
    Word current = ++*state;
    --*state;
    Word result = (*state += input);
    return previous + current + result;
}
static char character(char value) { return value; }

static int arguments(int marker, ...) {
    va_list args;
    va_start(args, marker);
    int failed = va_arg(args, int) != -3 || va_arg(args, int) != 65535 ||
        va_arg(args, uint32_t) != UINT32_C(4000000000) ||
        va_arg(args, int64_t) != -INT64_C(1099511627776) ||
        va_arg(args, uint64_t) != UINT64_C(1099511627776) ||
        va_arg(args, intmax_t) != -INT64_C(1099511627776) ||
        va_arg(args, uintmax_t) != UINT64_C(1099511627776) ||
        va_arg(args, uintptr_t) != 7;
    va_end(args);
    return failed;
}

int main(void) {
    int8_t s8 = -3; uint8_t u8 = 255;
    int16_t s16 = -32768; uint16_t u16 = 65535;
    int32_t s32 = -INT32_C(2000000000); uint32_t u32 = UINT32_C(4000000000);
    int64_t s64 = -INT64_C(1099511627776); uint64_t u64 = UINT64_C(1099511627776);
    intmax_t minimum = s64; uintmax_t maximum = u64;
    uintptr_t address = 7;
    if (zero || s8 != -3 || u8 != 255 || s16 != -32768 || u16 != 65535 ||
        s32 != -INT32_C(2000000000) || u32 != UINT32_C(4000000000) ||
        s64 != -INT64_C(1099511627776) || u64 != UINT64_C(1099511627776)) return 1;
    if (sizeof(s8) != 1 || sizeof(u8) != 1 || sizeof(s16) != 2 || sizeof(u16) != 2 ||
        sizeof(s32) != 4 || sizeof(u32) != 4 || sizeof(s64) != 8 || sizeof(u64) != 8 ||
        sizeof(address) != sizeof(void *)) return 2;

    Word plain = 7;
    Word copy = plain;
    ++plain;
    plain += 2;
    if (plain != 10 || copy != 7) return 3;
    Word state = 1;
    Word *pointer = &state;
    if (update(pointer, 4) != 13 || state != 7) return 4;
    Update indirect = update;
    if (indirect(pointer, 1) != 28 || state != 10) return 5;
    Character letter = character;
    if (letter('Q') != 'Q' || arguments(0, s8, u16, u32, s64, u64,
                                      minimum, maximum, address)) return 6;

    /* 各宽度整数的源布局仍供 ByteRepr、字段更新及 memcpy 使用。 */
    struct Widths source = {s8, u8, s16, u16, s32, u32, s64, u64};
    struct Widths target = {0};
    memcpy(&target, &source, sizeof(source));
    if (target.s8 != s8 || target.u8 != u8 || target.s16 != s16 || target.u16 != u16 ||
        target.s32 != s32 || target.u32 != u32 || target.s64 != s64 || target.u64 != u64) return 7;
    struct Widths *fields = &target;
    uint32_t before = fields->u32++;
    uint32_t result = (fields->u32 += 3);
    return before != UINT32_C(4000000000) || result != UINT32_C(4000000004) ||
           target.u32 != UINT32_C(4000000004);
}
