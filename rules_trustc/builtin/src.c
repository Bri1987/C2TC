// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#if defined(__linux__)
#include <byteswap.h>
unsigned short f4(unsigned short x) { return bswap_16(x); }
unsigned int f5(unsigned int x) { return bswap_32(x); }
unsigned long long f6(unsigned long long x) { return bswap_64(x); }
#endif
int f12(long a, long b, long *r) { return __builtin_mul_overflow(a, b, r); }
int f13(long long a, long long b, long long *r) {
  return __builtin_mul_overflow(a, b, r);
}

void *f14(void *dst, const void *src, __SIZE_TYPE__ n) {
  return __builtin_memcpy(dst, src, n);
}

int f15(__SIZE_TYPE__ lhs, __SIZE_TYPE__ rhs, __SIZE_TYPE__ *result) {
  return __builtin_add_overflow(lhs, rhs, result);
}

int f16(__SIZE_TYPE__ lhs, __SIZE_TYPE__ rhs, __SIZE_TYPE__ *result) {
  return __builtin_mul_overflow(lhs, rhs, result);
}

int f17(int lhs, int rhs, __SIZE_TYPE__ *result) {
  return __builtin_mul_overflow(lhs, rhs, result);
}

float f18(const char *tagp) { return __builtin_nanf(tagp); }
