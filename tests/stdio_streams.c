#include <errno.h>
#include <stdio.h>

int main(int argc, char **argv) {
    void *output = stdout;
    if ((FILE *)output != stdout) return 13;
    FILE *(*open_file)(void) = tmpfile;
    void (*reset)(FILE *) = rewind;
    int (*read_byte)(FILE *) = fgetc;
    FILE *file = open_file();
    if (!file) return 1;
    if (argc > 1) {
        if (argv[1][0] == 'n') { fclose(file); return read_byte(NULL); }
        fclose(file);
        reset(file);
        return 90;
    }
    int values[2] = { 17, 29 }, readback[2] = {0};
    if (fwrite(values, sizeof(int), 2, file) != 2) return 2;
    reset(file);
    if (fread(readback, sizeof(int), 2, file) != 2 || readback[0] != 17 || readback[1] != 29) return 3;
    if (read_byte(file) != EOF || !feof(file)) return 4;
    errno = 37;
    reset(file);
    if (feof(file) || ferror(file) || ftell(file) != 0 || errno != 37) return 5;
    if (fputc('a', file) != 'a') return 6;
    reset(file);
    if (read_byte(file) != 'a') return 7;
    if (fclose(file) != 0) return 8;
    FILE *readonly = fopen("/dev/null", "r");
    if (!readonly || fputc('x', readonly) != EOF || !ferror(readonly) || errno != EBADF) return 9;
    reset(readonly);
    if (ferror(readonly) || feof(readonly) || ftell(readonly) != 0 || fclose(readonly)) return 10;
    FILE *writeonly = fopen("/dev/null", "w");
    if (!writeonly || read_byte(writeonly) != EOF || !ferror(writeonly) || errno != EBADF) return 11;
    reset(writeonly);
    if (ferror(writeonly) || fclose(writeonly)) return 12;
    errno = 0;
    FILE *missing = fopen("/dev/null/not-a-directory", "r");
    return missing != NULL || errno != ENOTDIR;
}
