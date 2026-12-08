#include <stdio.h>
#include <string.h>

struct Record {
    int left;
    int right;
};

static unsigned local_checksum(unsigned seed) {
    int scalar_root = (int)seed;
    int *scalar = &scalar_root;
    *scalar = *scalar + 4;
    scalar_root = scalar_root + 1;

    unsigned array_root[4] = {5, 7, 11, 13};
    unsigned *base = array_root;
    unsigned *second = base + 1;
    unsigned *alias = second;
    if (alias == 0 || alias != second) return 0;
    alias[0] = base[0] + (unsigned)*scalar;
    array_root[3] = second[0] + array_root[2];
    return (unsigned)scalar_root + array_root[3];
}

static int bump(int *p) {
    *p = *p + 2;
    return *p;
}

static int check_escape(void) {
    int escaped_root = 13;
    int *original = &escaped_root;
    int *alias = original;
    void *opaque = alias;
    int *restored = opaque;
    void *second_view = original;
    if (opaque != second_view || restored != original) return -1;
    *restored = 17;

    int call_root = 9;
    int *callee_alias = &call_root;
    int call_result = bump(callee_alias);
    if (call_result != call_root || *original != escaped_root) return -2;

    unsigned escaping_array[3] = {2, 4, 6};
    unsigned *array_base = escaping_array;
    unsigned *array_second = array_base;
    ++array_second;
    void *erased_array = array_second;
    unsigned *restored_array = erased_array;
    *restored_array = 19;
    if (*array_second != 19 || array_base[2] != 6) return -3;
    unsigned copied = 0;
    memcpy(&copied, erased_array, sizeof copied);
    if (copied != 19) return -4;

    struct Record record = {3, 4};
    int *field = &record.right;
    void *field_opaque = field;
    int *field_restored = field_opaque;
    *field_restored = *original + call_result;
    return record.right;
}

static int check_pointer_slot(void) {
    int slot_root = 41;
    int *pointer = &slot_root;
    int **slot = &pointer;
    **slot = **slot + 1;
    return *pointer;
}

static int check_copy_loop(void) {
    unsigned char source_bytes[4] = {1, 3, 5, 7};
    unsigned char target_bytes[4] = {0, 0, 0, 0};
    unsigned char *source = source_bytes;
    unsigned char *target = target_bytes;
    for (unsigned i = 0; i < 4; ++i) target[i] = source[i];
    return target[2];
}

int main(void) {
    unsigned result = 0;
    for (unsigned i = 0; i < 100000; ++i)
        result += local_checksum(i % 101);
    int escaped = check_escape();
    printf("%u %d\n", result, escaped);
    return escaped != 28 || check_pointer_slot() != 42 || check_copy_loop() != 5;
}
