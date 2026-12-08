#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct Row { uint32_t a[4]; };

static struct Row *pick(struct Row *p, unsigned *calls) {
  ++*calls;
  return p;
}

int main(void) {
  struct Row initial = {{10, 20, 30, 40}};
  void *storage = malloc(sizeof(initial));
  if (!storage)
    return 1;
  memcpy(storage, &initial, sizeof(initial));
  uint32_t *words = storage;
  struct Row *p = (struct Row *)words;
  unsigned calls = 0, index = 1;
  uint32_t old = pick(p, &calls)->a[index++]++;
  uint32_t value = (pick(p, &calls)->a[index++] = 55);
  int status = old != 20 || value != 55 || index != 3 || calls != 2 ||
               p->a[0] != 10 || p->a[1] != 21 || p->a[2] != 55 || p->a[3] != 40;
  free(storage);
  return status;
}
