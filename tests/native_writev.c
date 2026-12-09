#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/uio.h>
#include <unistd.h>

int main(void) {
  int fds[2];
  assert(pipe(fds) == 0);
  char bytes[] = "012345";
  struct iovec vectors[] = {
      {NULL, 0}, {bytes + 1, 3}, {bytes + 2, 2}, {bytes + 6, 0}};
  struct iovec copied[4];
  memcpy(copied, vectors, sizeof(copied));

  errno = EDOM;
  assert(writev(fds[1], copied, 4) == 5 && errno == EDOM);
  char output[6] = {0};
  assert(read(fds[0], output, 5) == 5);
  assert(strcmp(output, "12323") == 0);
  assert(writev(fds[1], NULL, 0) == 0);
  assert(writev(-1, vectors, 4) == -1 && errno == EBADF);
  assert(writev(fds[1], vectors, -1) == -1 && errno == EINVAL);

  assert(close(fds[0]) == 0);
  assert(close(fds[1]) == 0);
  puts(output);
  return 0;
}
