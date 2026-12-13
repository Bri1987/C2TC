// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <sys/time.h>
#include <time.h>
#include <utime.h>
#include <sys/resource.h>

typedef struct tm t1;
typedef struct timeval t2;
typedef struct timespec t3;

time_t f1(time_t *t) { return time(t); }

int f2(clockid_t clk_id, struct timespec *tp) {
  return clock_gettime(clk_id, tp);
}

struct tm *f4(const time_t *timer, struct tm *result) {
  return gmtime_r(timer, result);
}

struct tm *f5(const time_t *timer, struct tm *result) {
  return localtime_r(timer, result);
}

size_t f6(char *s, size_t maxsize, const char *format, const struct tm *tp) {
  return strftime(s, maxsize, format, tp);
}

int f7(const char *file, const struct timeval tvp[2]) {
  return utimes(file, tvp);
}

int f8(struct timeval *tv, void *tz) { return gettimeofday(tv, tz); }

time_t f9(struct tm *value) { return mktime(value); }

struct tm *f10(const time_t *value) { return localtime(value); }

struct tm *f11(const time_t *value) { return gmtime(value); }

int f12(const char *path, const struct utimbuf *times) { return utime(path, times); }

time_t f13(struct tm *value) { return timegm(value); }

int f14(const struct timespec *request, struct timespec *remaining) {
  return nanosleep(request, remaining);
}

typedef struct itimerval t4;

typedef struct timezone t5;

typedef struct rlimit t6;

typedef struct rusage t7;
