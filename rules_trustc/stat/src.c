// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#undef _GNU_SOURCE
#define _GNU_SOURCE
#include <sys/stat.h>

typedef struct stat t1;

int f1(const char *pathname, struct stat *statbuf) {
  return stat(pathname, statbuf);
}

int f2(int fd, struct stat *statbuf) { return fstat(fd, statbuf); }

int f3(const char *pathname, mode_t mode) { return mkdir(pathname, mode); }

int f4(const char *pathname, struct stat *statbuf) {
  return lstat(pathname, statbuf);
}

int f5(int fd, mode_t mode) { return fchmod(fd, mode); }

int f6(int fd, const char *path, const struct timespec times[2], int flags) {
  return utimensat(fd, path, times, flags);
}

int f7(const char *path, mode_t mode) { return chmod(path, mode); }
