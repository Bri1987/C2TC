#include <assert.h>
#include <errno.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>

static int errors;

static int on_error(const char *path, int status) {
  assert(strcmp(path, "/proc/self/c2tc-missing-glob-directory") == 0);
  assert(status == ENOENT);
  glob_t nested = {0};
  assert(glob("/dev/zero", 0, NULL, &nested) == 0);
  assert(nested.gl_pathc == 1);
  globfree(&nested);
  ++errors;
  return 1;
}

int main(void) {
  glob_t result = {.gl_offs = 2};
  assert(glob("/dev/nu[l]l", GLOB_DOOFFS, NULL, &result) == 0);
  assert(result.gl_pathc == 1 && !result.gl_pathv[0] && !result.gl_pathv[1]);
  assert(!result.gl_pathv[3]);
  const char *first = result.gl_pathv[2];

  assert(glob("/dev/z[e]ro", GLOB_DOOFFS | GLOB_APPEND, NULL, &result) == 0);
  assert(result.gl_pathc == 2 && result.gl_offs == 2);
  assert(result.gl_pathv[2] == first && strcmp(first, "/dev/null") == 0);
  assert(strcmp(result.gl_pathv[3], "/dev/zero") == 0 && !result.gl_pathv[4]);

  glob_t snapshot;
  memcpy(&snapshot, &result, sizeof(result));
  assert(snapshot.gl_pathc == 2 && strcmp(snapshot.gl_pathv[3], "/dev/zero") == 0);
  globfree(&result);

  glob_t missing = {0};
  assert(glob("/proc/self/c2tc-missing-glob-directory/*", GLOB_ERR, on_error,
              &missing) == GLOB_ABORTED);
  assert(errors == 1);
  globfree(&missing);
  puts("native glob matched");
  return 0;
}
