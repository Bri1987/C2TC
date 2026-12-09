#include <getopt.h>
#include <stdio.h>
#include <string.h>

static int flag;
static const struct option long_options[] = {
    {"all", no_argument, 0, 'a'},
    {"alphabet", no_argument, 0, 'b'},
    {"color", optional_argument, 0, 'c'},
    {"colour", optional_argument, 0, 'c'},
    {"file", required_argument, 0, 'f'},
    {"toggle", no_argument, &flag, 42},
    {0, 0, 0, 0},
};

static int shadow(int optind) { return ++optind; }

static int scan(int argc, char **argv, const char *options, char **original,
                int use_long) {
    int count = 0;
    int long_index = -1;
    int code;
    do {
        code = use_long ? getopt_long(argc, argv, options, long_options, &long_index)
                        : getopt(argc, argv, options);
        int source = -1;
        size_t offset = 0;
        if (optarg) {
            for (int i = 0; i < argc; ++i) {
                size_t len = strlen(original[i]);
                for (size_t j = 0; j <= len; ++j) {
                    if (optarg == original[i] + j) {
                        source = i;
                        offset = j;
                    }
                }
            }
        }
        printf("%d %d %d %d %d %d %zu %s\n", code, optind, optopt, long_index, flag, source, offset,
               optarg ? optarg : "(null)");
        if (++count > 64) return 1;
    } while (code != -1);
    for (int i = 1; i < argc; ++i) printf("argv[%d]=%s\n", i, argv[i]);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3 || argc > 32) return 2;
    const char *options = argv[1];
    char *original[32] = {0};
    int *index = &optind;
    char **arg = &optarg;
    printf("initial %d %d %d %d %d\n", *index, opterr, optopt, !*arg, shadow(7));
    opterr = argv[2][0] != '0';
    int use_long = argv[2][0] == 'L';
    argc -= 2;
    argv += 2;
    for (int i = 0; i < argc; ++i) original[i] = argv[i];
    if (scan(argc, argv, options, original, use_long)) return 3;
    flag = 0;
    *index = 0;
    *arg = argv[0];
    for (int i = 0; i < argc; ++i) argv[i] = original[i];
    return scan(argc, argv, options, original, use_long);
}
