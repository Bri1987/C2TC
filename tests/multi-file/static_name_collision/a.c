#include <assert.h>
#include <string.h>

static int same_name_different_type = 1;
static int same_name_same_type = 5;

int a_foo() {
  int a_same_name_different_type = 7;
  return same_name_different_type + a_same_name_different_type - 7;
}
int a_bar() { return same_name_same_type; }

static const char *source_name(void) { return __func__; }
const char *b_name(void);

float b_foo();
int b_bar();

int main(void) {
  (void)sizeof(struct {
    int check : __builtin_types_compatible_p(
        __typeof__(same_name_different_type), int) ? 1 : -1;
  });
  assert(a_foo() == 1);
  assert(b_foo() == 1.0f);
  assert(a_bar() == 5);
  assert(b_bar() == 6);
  const char *name = source_name();
  assert(strcmp(name, "source_name") == 0 && strcmp(name, b_name()) == 0);
  assert(name == source_name() && name != b_name());
  return 0;
}
