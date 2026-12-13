// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <sys/ioctl.h>
#include <termios.h>

typedef struct termios t1;
typedef struct winsize t2;

int f1(int fd, int optional_actions, const struct termios *termios_p) {
  return tcsetattr(fd, optional_actions, termios_p);
}

int f2(int fd, struct termios *termios_p) { return tcgetattr(fd, termios_p); }

speed_t f3(const struct termios *t) { return cfgetispeed(t); }

int f5(struct termios *t, speed_t speed) { return cfsetispeed(t, speed); }

speed_t f4(const struct termios *t) { return cfgetospeed(t); }

int f6(struct termios *t, speed_t speed) { return cfsetospeed(t, speed); }
