#include <assert.h>

#include "header.h"

int main(void) {
  struct SharedValue own = {42};
  assert(helper(*value_field(&own)) == 43);
  return 0;
}
