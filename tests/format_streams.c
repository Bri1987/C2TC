#include <stdio.h>
#include <string.h>
#include <sys/types.h>

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    FILE *stream = fopen(argv[1], "w+");
    if (!stream) return 2;
    const char *format = "%s=%d\n";
    if (fprintf(stream, format, "value", 17) != 9) return 3;
    if (fflush(stream) != 0 || ftell(stream) != 9) return 4;
    if (fseek(stream, 0, SEEK_SET) != 0) return 5;
    int (*large_seek)(FILE *, off_t, int) = fseeko;
    if (large_seek(stream, 0, SEEK_CUR) != 0) return 13;
    char output[16] = {0};
    if (fread(output, 1, 9, stream) != 9 || strcmp(output, "value=17\n")) return 6;
    if (fclose(stream) != 0) return 7;
    FILE *out = stdout;
    if (fprintf(out, "out:%d\n", 7) != 6) return 8;
    if (fprintf(stderr, "%s", "err\n") != 4) return 9;
    if (printf("%s:%d\n", "direct", 2) != 9) return 10;
    if (printf("plain\n") != 6) return 11;
    if (printf(format, "dynamic", 3) != 10) return 12;
    return 0;
}
