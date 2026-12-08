#include <assert.h>
#include <stddef.h>

#include "header.h"

int main(void) {
  struct container c = {NULL, 42};
  touch(&c);
#include "local_values.h"
  assert(local_values[0] == 42);
  assert(c.x == 42);
  assert(c.p == NULL);
  struct opaque *middle = opaque_at(1);
  assert(middle == opaque_at(1));
  assert(middle < opaque_at(2));
  assert(middle != opaque_at(0));
  return 0;
}
