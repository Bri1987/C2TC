// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#undef _GNU_SOURCE
#define _GNU_SOURCE
#include <string.h>
#include <strings.h>
#include <wchar.h>

void *f1(void *dst, const void *src, size_t n) { return memcpy(dst, src, n); }

void *f2(void *dst, int c, size_t n) { return memset(dst, c, n); }

int f3(const void *s1, const void *s2, size_t n) { return memcmp(s1, s2, n); }

void *f4(void *dst, const void *src, size_t n) { return memmove(dst, src, n); }

#ifndef __cplusplus
char *f5(const char *a0, int a1) { return (strchr)(a0, a1); }
#endif

size_t f7(const char *a0) { return strlen(a0); }

int f8(const char *a0, const char *a1) { return strcmp(a0, a1); }

int f9(const char *a0, const char *a1, size_t a2) {
  return strncmp(a0, a1, a2);
}

#ifndef __cplusplus
void *f10(const void *a0, int a1, size_t a2) { return (memchr)(a0, a1, a2); }
#endif

#ifndef __cplusplus
char *f11(const char *a0, int a1) { return (strrchr)(a0, a1); }
#endif

char *f15(const char *a0) { return strdup(a0); }

size_t f16(const char *a0, const char *a1) { return strcspn(a0, a1); }

size_t f17(const char *a0, const char *a1) { return strspn(a0, a1); }

#ifndef __cplusplus
char *f18(const char *a0, const char *a1) { return (strstr)(a0, a1); }
#endif

#ifndef __cplusplus
char *f21(const char *a0, const char *a1) { return (strpbrk)(a0, a1); }
#endif

#if defined(__linux__) && !defined(__cplusplus)
void *f24(const void *a0, int a1, size_t a2) { return memrchr(a0, a1, a2); }
#endif

int f27(const char *a0, const char *a1) { return strcasecmp(a0, a1); }

#if defined(__linux__)
char *f28(int errnum, char *buf, size_t buflen) {
  return strerror_r(errnum, buf, buflen);
}
#elif defined(__APPLE__)
int f28(int errnum, char *buf, size_t buflen) {
  return strerror_r(errnum, buf, buflen);
}
#else
#error "Unsupported platform for strerror_r"
#endif

char *f29(char *dst, const char *src) { return strcpy(dst, src); }

char *f30(char *dst, const char *src) { return strcat(dst, src); }

void *f31(void *dst, const void *src, size_t n) {
  return __builtin_memmove(dst, src, n);
}

void *f32(void *dst, int value, size_t n) {
  return __builtin_memset(dst, value, n);
}

int f33(const void *left, const void *right, size_t n) {
  return __builtin_memcmp(left, right, n);
}

char *f34(char *dst, const char *src, size_t count) {
  return strncpy(dst, src, count);
}

int f35(const char *left, const char *right, size_t count) {
  return strncasecmp(left, right, count);
}

char *f36(char *dst, const char *src, size_t count) {
  return strncat(dst, src, count);
}

size_t f37(const wchar_t *text) { return wcslen(text); }

int f38(const wchar_t *left, const wchar_t *right) {
  return wcscmp(left, right);
}

int f39(const wchar_t *left, const wchar_t *right, size_t count) {
  return wcsncmp(left, right, count);
}

wchar_t *f40(wchar_t *dst, const wchar_t *src) {
  return wcscpy(dst, src);
}

char *f41(int error) { return strerror(error); }

char *f42(char *text, const char *delimiters, char **state) {
  return strtok_r(text, delimiters, state);
}

char *f43(char *text, const char *delimiters) {
  return strtok(text, delimiters);
}

char *f44(const char *text, size_t limit) { return strndup(text, limit); }

char *f45(char **text, const char *delimiters) {
  return strsep(text, delimiters);
}
