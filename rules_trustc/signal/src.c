// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#undef _GNU_SOURCE
#define _GNU_SOURCE
#include <signal.h>

typedef struct sigaction t1;
typedef siginfo_t t2;

int f1(int signum, const struct sigaction *act, struct sigaction *oldact) {
  return sigaction(signum, act, oldact);
}

void (*f2(int signum, void (*handler)(int)))(int) {
  return signal(signum, handler);
}

typedef sigset_t t3;
