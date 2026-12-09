#include <assert.h>

static int scan(int n) {
  int total = 0;
  for (int i = 0; i < n; i++) {
    int j = 0;
    while (j < 10) {
      if (j == 5) {
        goto next;
      }
      total += 1;
      j++;
    }
    total += 100;
  next:
    total += 1000;
  }
  return total;
}

static int nested_backward_jump(int stop_at) {
  int offset = 0;
again:
  if (offset < 8) {
    if (offset == stop_at) goto match;
    ++offset;
    goto again;
  match:
    return offset + 10;
  }
  return -1;
}

int main(void) {
  assert(scan(2) == 2010);
  assert(nested_backward_jump(3) == 13);
  assert(nested_backward_jump(8) == -1);
  return 0;
}
