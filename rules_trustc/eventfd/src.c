#undef _GNU_SOURCE
#define _GNU_SOURCE

#ifdef __linux__
#include <sys/eventfd.h>

int f4(unsigned int initval, int flags) { return eventfd(initval, flags); }
#endif
