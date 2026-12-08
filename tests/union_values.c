#include <stdint.h>
union Number { int integer; float real; unsigned char bytes[4]; };
union WideNumber { int integer; int64_t wide; };
union Storage { union Number number; void *aligner; };
struct StorageBox { union Storage payload; int tail; };
static union Storage stored = {.number = {.integer = 9}};
static union Storage copy_storage(union Storage value) { return value; }
static union WideNumber make_wide(int value) { union WideNumber result = {.integer = value}; return result; }
static union Number make_number(int value) { union Number result = {.integer = value}; return result; }
static union Number *once(union Number *number, int *calls) { ++*calls; return number; }
static union Number shift(union Number number, int delta) { number.integer += delta; return number; }
int main(void) {
    union Number value = {.integer = 7};
    union Number copy = shift(value, 4);
    if (value.integer != 7 || copy.integer != 11) return 1;
    value.real = 1.0f;
    if (value.integer != 1065353216) return 2;
    union Number bytes = {.bytes = {1, 2, 3, 4}};
    if ((uint32_t)bytes.integer != 0x04030201u) return 3;
    unsigned char *data = bytes.bytes;
    data[1] = 5;
    if ((uint32_t)bytes.integer != 0x04030501u) return 4;
    int *alias = &value.integer;
    union Number replacement = {.integer = 31};
    value = replacement;
    if (*alias != 31) return 5;
    int calls = 0;
    once(&value, &calls)->integer += 2;
    if (calls != 1 || value.integer != 33 || make_number(17).integer != 17) return 6;
    union Number zero = {0};
    /* 临时联合体按成员宽度解码，不能把整个较大的 union 缓冲传给标量 codec。 */
    if (make_wide(23).integer != 23) return 7;
    /* Unused pointer members affect layout, not codecs for accessed members. */
    struct StorageBox box = {.payload = {.number = {.integer = 19}}, .tail = 7};
    union Storage copied = copy_storage(stored);
    if (copied.number.integer != 9 || box.payload.number.integer != 19) return 8;
    copied = box.payload;
    int *member = &copied.number.integer;
    *member = 23;
    if (copied.number.integer != 23 || box.payload.number.integer != 19 || box.tail != 7) return 9;
    unsigned char *raw = (unsigned char *)&copied;
    raw[0] = 5;
    if (copied.number.integer != 5 || copy_storage(copied).number.integer != 5) return 10;
    if (sizeof(copied) != sizeof(void *) ||
        _Alignof(union Storage) != _Alignof(void *)) return 11;
    return zero.integer != 0 || sizeof(value) != sizeof(int);
}
