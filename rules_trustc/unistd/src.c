// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#undef _GNU_SOURCE
#define _GNU_SOURCE
#include <unistd.h>
#include <sys/utsname.h>

typedef struct utsname t1;

int f1(int fd) { return close(fd); }

off_t f2(int fd, off_t offset, int whence) { return lseek(fd, offset, whence); }

ssize_t f3(int fd, void *buf, size_t count) { return read(fd, buf, count); }

int f4(const char *pathname) { return unlink(pathname); }

int f5(int pipefd[2]) { return pipe(pipefd); }

int f6(int fd, off_t length) { return ftruncate(fd, length); }

int f7(int fd) { return isatty(fd); }

uid_t f8(void) { return geteuid(); }

int f9(char *name, size_t len) { return gethostname(name, len); }

ssize_t f10(int fd, const void *buf, size_t count) {
  return write(fd, buf, count);
}

int f11(const char *pathname) { return rmdir(pathname); }

int f12(int fd, uid_t owner, gid_t group) { return fchown(fd, owner, group); }

int f13(const char *path, uid_t owner, gid_t group) {
  return chown(path, owner, group);
}

int f14(const char *path, char *const argv[]) { return execv(path, argv); }

#include <grp.h>

int f15(int count, gid_t *list) { return getgroups(count, list); }

int f16(size_t count, const gid_t *list) { return setgroups(count, list); }

char *f17(char *buf, size_t size) { return getcwd(buf, size); }
