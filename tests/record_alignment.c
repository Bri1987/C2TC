#include <stddef.h>
#include <stdint.h>
#include <string.h>
struct __attribute__((aligned(32))) Aligned { unsigned char lead; int value; };
union __attribute__((aligned(16))) UnionAligned { int value; char bytes[16]; };
struct AlignedMember { char lead; _Alignas(32) int count; };
struct AlignedPointer { int *pointer; int count __attribute__((aligned(32))); };
struct __attribute__((packed)) PackedBytes {
    unsigned char tag;
    unsigned int count;
    unsigned char tail[3];
};
typedef int Count;
_Alignas(64) static const unsigned char table[64] = {42};
int main(void) {
    int aligned_scalar __attribute__((aligned(64))) = 0;
    if (sizeof(++aligned_scalar) != sizeof(Count) || aligned_scalar != 0 ||
        __alignof__(aligned_scalar) != 64 || _Alignof(int) != _Alignof(Count)) return 2;
    if (sizeof(void *) != __SIZEOF_POINTER__ ||
        sizeof(long double) != __SIZEOF_LONG_DOUBLE__) return 3;
    struct Aligned aligned[2] = {{1, 2}, {3, 4}}, output[2];
    memcpy(output, aligned, sizeof(aligned));
    if (output[1].value != 4 || _Alignof(struct Aligned) != 32 || sizeof(struct Aligned) != 32) return 1;
    struct AlignedMember native = {1, 12};
    struct AlignedPointer managed = {&native.count, 17}, managed_copy = {0};
    if (offsetof(struct AlignedMember, count) != 32 ||
        offsetof(struct AlignedPointer, count) != 32 ||
        _Alignof(struct AlignedMember) != 32 || _Alignof(struct AlignedPointer) != 32)
        return 4;
    memcpy(&managed_copy, &managed, sizeof(managed));
    if (managed_copy.pointer != &native.count || *managed_copy.pointer != 12 ||
        managed_copy.count != 17)
        return 5;
    const unsigned char *bytes = table;
    if ((uintptr_t)bytes % 64 != 0 || bytes[0] != 42 || bytes[63] != 0)
        return 6;
    _Alignas(64) unsigned char local[128] = {17};
    unsigned char *local_bytes = local;
    local_bytes[127] = 23;
    if ((uintptr_t)local_bytes % 64 != 0 || local_bytes[0] != 17 ||
        local[127] != 23)
        return 7;
    struct PackedBytes packed = {3, 17, {4, 5, 6}}, packed_copy = {0};
    unsigned char *tail = packed.tail;
    tail[2] = 21;
    memcpy(&packed_copy, &packed, sizeof(packed));
    if (sizeof(packed) != 8 || _Alignof(struct PackedBytes) != 1 ||
        offsetof(struct PackedBytes, count) != 1 ||
        packed_copy.tag != 3 || packed_copy.count != 17 ||
        packed_copy.tail[2] != 21)
        return 8;
    unsigned char encoded[sizeof(packed)];
    unsigned int count;
    memcpy(encoded, &packed, sizeof(packed));
    memcpy(&count, encoded + offsetof(struct PackedBytes, count), sizeof(count));
    if (encoded[0] != 3 || count != 17 || encoded[7] != 21) return 9;
    union UnionAligned uni = {.value = 12}, uni_copy = {0};
    memcpy(&uni_copy, &uni, sizeof(uni));
    return uni_copy.value != 12 || _Alignof(union UnionAligned) != 16;
}
