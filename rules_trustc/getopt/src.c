#include <getopt.h>

int f1(int argc, char **argv, const char *options) {
  return getopt(argc, argv, options);
}

char *f2(void) { return optarg; }
int f3(void) { return optind; }
int f4(void) { return opterr; }
int f5(void) { return optopt; }

typedef struct option t1;

int f6(int argc, char **argv, const char *options,
       const struct option *long_options, int *long_index) {
  return getopt_long(argc, argv, options, long_options, long_index);
}
