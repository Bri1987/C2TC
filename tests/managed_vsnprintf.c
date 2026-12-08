#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int render(char *out, size_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
static int render(char *out, size_t size, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(out, size, fmt, args);
    va_end(args);
    return written;
}

static int render_exact(char *out, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vsprintf(out, fmt, args);
    va_end(args);
    return written;
}

static int render_stream(FILE *out, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vfprintf(out, fmt, args);
    va_end(args);
    return written;
}

static int render_allocated(char **out, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vasprintf(out, fmt, args);
    va_end(args);
    return written;
}

static int render_stdout(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = vprintf(fmt, args);
    va_end(args);
    return written;
}

int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) {
        char short_output[3];
        return render_exact(short_output, "%s", "abc");
    }
    char narrow[3] = {'a', 'b', 'c'};
    char buf[12];
    int count = -1;
    int n = render(buf, sizeof buf, "[%+05d|%.*s]%n(%0.1f)%%",
                   -7, 2, narrow, &count, 2.5);
    if (n != 16 || count != 10 || strcmp(buf, "[-0007|ab](") != 0) return 1;
    if (render(0, 0, "%hhd %llu", 257, 123ULL) != 5) return 2;
    if (render(buf, sizeof buf, "%zu:%ld:%c", (size_t)19, 23L, 'x') != 7 ||
        strcmp(buf, "19:23:x") != 0) return 3;

    char exact[24] = "abcdefghijklmnopqrstuvw";
    count = -1;
    n = render_exact(exact + 2, "[%+05d|%.*s]%n(%0.1f)%%",
                     -7, 2, narrow, &count, 2.5);
    if (n != 16 || count != 10 || strcmp(exact + 2, "[-0007|ab](2.5)%") != 0 ||
        exact[0] != 'a' || exact[1] != 'b' || exact[19] != 't') return 4;
    char embedded[5] = {'a', 'b', 'c', 'd', 'e'};
    if (render_exact(embedded + 1, "%c%c", 0, 'X') != 2 ||
        embedded[0] != 'a' || embedded[1] != 0 || embedded[2] != 'X' ||
        embedded[3] != 0 || embedded[4] != 'e') return 5;
    FILE *stream = tmpfile();
    if (!stream) return 6;
    count = -1;
    n = render_stream(stream, "%.*s:%c:%n%d", 2, narrow, 0, &count, 42);
    rewind(stream);
    char actual[7];
    size_t length = fread(actual, 1, sizeof actual, stream);
    int closed = fclose(stream);
    if (n != 7 || count != 5 || length != 7 || closed != 0 ||
        memcmp(actual, "ab:\0:42", 7) != 0) return 7;
    char *allocated = NULL;
    count = -1;
    n = render_allocated(&allocated, "%c%s%n", 0, "abc", &count);
    if (n != 4 || count != 4 || !allocated ||
        memcmp(allocated, "\0abc", 5) != 0) return 8;
    free(allocated);
    count = -1;
    n = render_stdout("%s=%d%n\n", "result", 42, &count);
    return n != 10 || count != 9;
}
