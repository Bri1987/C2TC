#include <sys/uio.h>

typedef struct iovec t1;

ssize_t f1(int fd, const struct iovec *vectors, int count) {
  return writev(fd, vectors, count);
}

ssize_t f2(int fd, const struct iovec *vectors, int count) {
  return readv(fd, vectors, count);
}
