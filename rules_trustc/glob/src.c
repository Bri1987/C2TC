#include <glob.h>

typedef glob_t t1;

int f1(const char *pattern, int flags,
       int (*errfunc)(const char *, int), glob_t *result) {
  return glob(pattern, flags, errfunc, result);
}

void f2(glob_t *result) { globfree(result); }
