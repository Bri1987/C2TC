#include <stdio.h>
#include <string.h>

int main(void) {
    FILE *stream = fopen("stdio-native.tmp", "w+");
    if (!stream) return 1;
    if (setvbuf(stream, NULL, _IOFBF, 8192)) return 2;
    if (fwrite("abcde", 1, 5, stream) != 5 || fflush(NULL)) return 3;
    FILE *reader = fopen("stdio-native.tmp", "r");
    if (!reader) return 4;
    char bytes[8] = {0};
    size_t n = fread(bytes, 2, 3, reader);
    printf("partial:%zu:%d\n", n, feof(reader) != 0);
    if (n != 2 || memcmp(bytes, "abcde", 5) || fclose(reader)) return 5;
    if (fseeko(stream, 0, SEEK_SET)) return 6;
    bytes[0] = 'x';
    char *one = fgets(bytes, 1, stream);
    printf("one:%d:%d:%ld\n", one == bytes, bytes[0], ftell(stream));
    if (one != bytes || bytes[0] || ftell(stream) != 0) return 7;
    if (!fgets(bytes, 8, stream) || strcmp(bytes, "abcde")) return 8;
    if (fseek(stream, 0, SEEK_SET) || fwrite("WXYZ", 2, 2, stream) != 2) return 9;
    if (fprintf(stream, "%c", '!') != 1 || fclose(stream)) return 10;
    stream = fopen("stdio-native.tmp", "r");
    if (!stream || !fgets(bytes, 8, stream)) return 11;
    printf("result:%s\n", bytes);
    return fclose(stream);
}
