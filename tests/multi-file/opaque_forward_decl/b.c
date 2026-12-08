#include "header.h"

void touch(struct container *c) {
#include "local_values.h"
  c->x = local_values[0];
  (void)c->p;
}

struct opaque {
  int code;
  int extra;
};

struct opaque *opaque_at(int index) {
  static struct opaque records[] = {{1, 0}, {2, 0}, {3, 0}};
  return &records[index];
}
