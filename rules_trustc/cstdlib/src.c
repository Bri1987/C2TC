// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdlib.h>

void f1(void) { return abort(); }

void f2(void *a0) { return free(a0); }

void *f3(size_t a0) { return malloc(a0); }

void *f4(void *a0, size_t a1) { return realloc(a0, a1); }

void *f5(size_t nmemb, size_t size) { return calloc(nmemb, size); }

char *f6(const char *name) { return getenv(name); }

int f7(const char *name, const char *value, int overwrite) {
  return setenv(name, value, overwrite);
}

void *f8(const void *key, const void *base, size_t nmemb, size_t size,
         int (*compar)(const void *, const void *)) {
  return bsearch(key, base, nmemb, size, compar);
}

void f9(void *base, size_t nmemb, size_t size,
        int (*compar)(const void *, const void *)) {
  return qsort(base, nmemb, size, compar);
}

char *f10(const char *path, char *resolved_path) {
  return realpath(path, resolved_path);
}

double f11(const char *text, char **end) { return strtod(text, end); }

long f12(const char *text, char **end, int base) {
  return strtol(text, end, base);
}

long long f13(const char *text, char **end, int base) {
  return strtoll(text, end, base);
}

unsigned long long f14(const char *text, char **end, int base) {
  return strtoull(text, end, base);
}

#ifdef __GLIBC__
void *f15(void *ptr, size_t count, size_t size) {
  return reallocarray(ptr, count, size);
}
#endif

int f16(void (*fn)(void)) { return atexit(fn); }
