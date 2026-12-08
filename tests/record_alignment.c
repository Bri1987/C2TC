#include <string.h>
struct __attribute__((aligned(32))) Aligned { unsigned char lead; int value; };
union __attribute__((aligned(16))) UnionAligned { int value; char bytes[16]; };
typedef int Count;
int main(void) {
    int aligned_scalar __attribute__((aligned(64))) = 0;
    if (sizeof(++aligned_scalar) != sizeof(Count) || aligned_scalar != 0 ||
        __alignof__(aligned_scalar) != 64 || _Alignof(int) != _Alignof(Count)) return 2;
    if (sizeof(void *) != __SIZEOF_POINTER__ ||
        sizeof(long double) != __SIZEOF_LONG_DOUBLE__) return 3;
    struct Aligned aligned[2] = {{1, 2}, {3, 4}}, output[2];
    memcpy(output, aligned, sizeof(aligned));
    if (output[1].value != 4 || _Alignof(struct Aligned) != 32 || sizeof(struct Aligned) != 32) return 1;
    union UnionAligned uni = {.value = 12}, uni_copy = {0};
    memcpy(&uni_copy, &uni, sizeof(uni));
    return uni_copy.value != 12 || _Alignof(union UnionAligned) != 16;
}
