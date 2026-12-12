#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

struct Outputs { char text[12]; int number; int *pointer; };
static int calls;
static const char *once_text(const char *value) { ++calls; return value; }
static int *once_output(int *value) { ++calls; return value; }

static int numbers(void) {
    signed char hh = 0; unsigned char uhh = 0;
    short h = 0; unsigned short uh = 0;
    int d = 0, i = 0; unsigned u = 0, o = 0, x = 0;
    long l = 0; unsigned long ul = 0;
    long long ll = 0; unsigned long long ull = 0;
    intmax_t j = 0; uintmax_t uj = 0;
    ptrdiff_t t = 0; size_t z = 0;
    if (sscanf("-12 250 -1234 65000", "%hhd %hhu %hd %hu", &hh, &uhh, &h, &uh) != 4 ||
        hh != -12 || uhh != 250 || h != -1234 || uh != 65000) return 1;
    if (sscanf("-17 077 32 17 0x2a", "%d %i %u %o %x", &d, &i, &u, &o, &x) != 5 ||
        d != -17 || i != 63 || u != 32 || o != 15 || x != 42) return 2;
    if (sscanf("-12345 12345 -9876543210 9876543210", "%ld %lu %lld %llu", &l, &ul, &ll, &ull) != 4 ||
        l != -12345 || ul != 12345 || ll != -9876543210LL || ull != 9876543210ULL) return 3;
    if (sscanf("-765 765 -321 321", "%jd %ju %td %zu", &j, &uj, &t, &z) != 4 ||
        j != -765 || uj != 765 || t != -321 || z != 321) return 4;
    d = 0; l = 0; ll = 0; u = 0; ul = 0; ull = 0;
    const char *signed_format = "%zd", *unsigned_format = "%tu", *count_format = "abc%zn";
    if (_Generic((size_t)0,
        unsigned int: sscanf("-123", signed_format, &d),
        unsigned long: sscanf("-123", signed_format, &l),
        unsigned long long: sscanf("-123", signed_format, &ll)) != 1 || d + l + ll != -123) return 6;
    if (_Generic((ptrdiff_t)0,
        int: sscanf("321", unsigned_format, &u),
        long: sscanf("321", unsigned_format, &ul),
        long long: sscanf("321", unsigned_format, &ull)) != 1 || u + ul + ull != 321) return 7;
    d = 0; l = 0; ll = 0;
    if (_Generic((size_t)0,
        unsigned int: sscanf("abc", count_format, &d),
        unsigned long: sscanf("abc", count_format, &l),
        unsigned long long: sscanf("abc", count_format, &ll)) != 0 || d + l + ll != 3) return 8;
    float f = 0; double real = 0; long double wide = 0;
    if (sscanf("0x1.8p+1 -12.5e-1 6.25", "%a %lf %Lg", &f, &real, &wide) != 3 ||
        f != 3 || real != -1.25 || wide != 6.25L) return 5;
    return 0;
}

static int strings(void) {
    int value = 17;
    struct Outputs output = {{0}, 0, &value};
    char chars[4] = "xxx", tail[8] = {0};
    if (sscanf("word 23", "%s%d", output.text, &output.number) != 2 ||
        strcmp(output.text, "word") || output.number != 23 || *output.pointer != 17) return 1;
    if (sscanf("raw", "%s", (char *)&output) != 1 || strcmp(output.text, "raw") ||
        *output.pointer != 17 || output.number != 23) return 6;
    if (sscanf("one two", "%s%s", output.text, output.text) != 2 ||
        strcmp(output.text, "two") || *output.pointer != 17) return 7;
    if (sscanf("abcd/rest", "%3c%[^/]", chars, tail) != 2 ||
        memcmp(chars, "abc", 3) || strcmp(tail, "d")) return 2;
    if (sscanf("]-ab!", "%[]a-b-]", tail) != 1 || strcmp(tail, "]-ab")) return 3;
    if (sscanf("skip 31 end", "%*s %d %3s", &output.number, output.text + 2) != 2 ||
        output.number != 31 || strcmp(output.text + 2, "end")) return 4;
    wchar_t word[8] = {0}, letter = 0, set[8] = {0};
    if (sscanf("wide Z abc!", "%ls %lc %l[a-c]", word, &letter, set) != 3 ||
        word[0] != L'w' || word[4] != 0 || letter != L'Z' || set[2] != L'c' || set[3]) return 5;
    return 0;
}

static int counts_and_aliases(void) {
    int out = 0, used = -1; signed char tiny = -1; short small = -1;
    long large = -1; long long larger = -1; intmax_t biggest = -1; ptrdiff_t diff = -1;
    if (sscanf(" 12/34!", "%n%d/%d%n", &used, &out, &out, &used) != 2 ||
        out != 34 || used != 6) return 1;
    if (sscanf("x", "x%hhn%hn%ln%lln%jn%tn", &tiny, &small, &large, &larger, &biggest, &diff) != 0 ||
        tiny != 1 || small != 1 || large != 1 || larger != 1 || biggest != 1 || diff != 1) return 2;
    if (sscanf(once_text("7 8"), once_text("%d%d"), once_output(&out), once_output(&out)) != 2 ||
        out != 8 || calls != 4) return 3;
    char format[] = "[%3d] %% %*s %d";
    int (*scan)(const char *, const char *, ...) = sscanf;
    if (scan("[123] % skip 5", format, &used, &out) != 2 || used != 123 || out != 5) return 4;
    if (sscanf("x", "%d", (int *)0) != 0) return 5;
    void *null = NULL;
    if (sscanf("0x0", "%p", &null) != 1 || null) return 6;
    if (sscanf(once_text("7"), "%*d") != 0 || calls != 5) return 7;
    if (scan(once_text("8"), "%*d") != 0 || calls != 6) return 8;
    return 0;
}

static int pointer_values(void) {
    int values[3] = {17, 23, 29};
    struct Outputs record = {{0}, 31, values};
    char text[96];
    void *first = NULL, *second = NULL;
    int used = -1;
    snprintf(text, sizeof text, "%p %p", (void *)&values[1], (void *)&record.number);
    if (sscanf(text, "%p %p%n", &first, &second, &used) != 2 ||
        first != &values[1] || second != &record.number || used != (int)strlen(text)) return 1;
    *(int *)first = 37;
    if (values[1] != 37 || *(int *)second != 31 || record.pointer != values) return 2;
    if (sscanf(text, "%p %p", &first, &first) != 2 || first != &record.number) return 3;
    int *heap = malloc(sizeof *heap);
    if (!heap) return 4;
    *heap = 41;
    snprintf(text, sizeof text, "%p", (void *)heap);
    if (sscanf(text, "%p", &first) != 1 || first != heap || *(int *)first != 41) return 5;
    free(heap);
    return 0;
}

int main(int argc, char **argv) {
    int a = numbers(), b = strings(), c = counts_and_aliases();
    printf("numbers=%d strings=%d aliases=%d\n", a, b, c);
    if (a || b || c || pointer_values()) return 1;
    int value = 99, count = 99; char small[4] = "xxx";
    int rc = sscanf("", "%d", &value);
    printf("empty=%d value=%d\n", rc, value);
    rc = sscanf("1", "%*d%d", &value);
    printf("suppressed-eof=%d value=%d\n", rc, value);
    rc = sscanf("", "%n%d", &count, &value);
    printf("count-eof=%d count=%d value=%d\n", rc, count, value);
    rc = sscanf("x", "%3c%n", small, &count);
    printf("partial-char=%d bytes=%d,%d,%d count=%d\n", rc, small[0], small[1], small[2], count);
    rc = sscanf("-", "%d%n", &value, &count);
    printf("sign=%d value=%d count=%d\n", rc, value, count);
    if (argc > 1) {
        if (argv[1][0] == 's') sscanf("overflow", "%s", small);
        if (argv[1][0] == 'c') sscanf("abcdef", "%6c", small);
        if (argv[1][0] == 'w') { wchar_t one[1]; sscanf("ab", "%ls", one); }
        if (argv[1][0] == 'n') sscanf("1", "%d", (int *)0);
        if (argv[1][0] == 'u') { int *heap = malloc(sizeof *heap); free(heap); sscanf("1", "%d", heap); }
        if (argv[1][0] == 'f') { char bad[] = "%[abc"; sscanf("a", bad, small); }
        if (argv[1][0] == 'p') {
            void *pointer = NULL;
            return sscanf("0x1", "%p", &pointer) == 1 && (uintptr_t)pointer == 1 ? 0 : 91;
        }
        if (argv[1][0] == 'd') {
            int *heap = malloc(sizeof *heap);
            if (!heap) return 92;
            char text[48]; void *pointer = NULL;
            uintptr_t address = (uintptr_t)heap;
            snprintf(text, sizeof text, "%p", (void *)heap);
            free(heap);
            return sscanf(text, "%p", &pointer) == 1 && (uintptr_t)pointer == address ? 0 : 93;
        }
        return 90;
    }
    return 0;
}
