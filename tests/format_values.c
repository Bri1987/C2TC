#include <stdio.h>
#include <string.h>

static char *output_once(char *output, int *calls) { ++*calls; return output; }
static const char *format_once(const char *format, int *calls) { ++*calls; return format; }
static size_t capacity_once(int *calls) { ++*calls; return 96; }
static int number_once(int *calls) { ++*calls; return 7; }

int main(void) {
    char output[96], inner[8];
    char dynamic[] = "%d:%s:%.2f";
    if (snprintf(output, sizeof output, dynamic, (signed char)-3, "ok", (float)1.5) != 10 ||
        strcmp(output, "-3:ok:1.50")) return 1;
    if (snprintf(output, sizeof output, "%ld/%llu/%04x/%c", -12345678901L,
                 123456789012ULL, 42U, 'A') != 32 ||
        strcmp(output, "-12345678901/123456789012/002a/A")) return 2;
    if (snprintf(output, 4, "%d:%s", 42, "ok") != 5 || strcmp(output, "42:")) return 3;
    if (snprintf(NULL, 0, "%s:%d", "ok", 4) != 4) return 4;
    if (snprintf(output, 1, "text") != 4 || output[0] != 0) return 5;
    if (snprintf(output, sizeof output, "%%") != 1 || strcmp(output, "%")) return 6;
    if (snprintf(output, sizeof output, "") != 0 || output[0] != 0) return 7;
    int out_calls = 0, format_calls = 0, capacity_calls = 0, value_calls = 0;
    if (snprintf(output_once(output, &out_calls), capacity_once(&capacity_calls),
                 format_once("%d:%s", &format_calls), number_once(&value_calls), "yes") != 5 ||
        strcmp(output, "7:yes")) return 8;
    if (out_calls != 1 || format_calls != 1 || capacity_calls != 1 || value_calls != 1) return 9;
    if (snprintf(output, sizeof output, "%d/%s", snprintf(inner, sizeof inner, "%d", 9), inner) != 3 ||
        strcmp(output, "1/9")) return 10;
    const char *plain = "literal";
    int ignored = 3;
    if (snprintf(output, sizeof output, plain, ignored++) != 7 || ignored != 4 ||
        strcmp(output, "literal")) return 11;
    if (snprintf(output, sizeof output, "%.3Lf/%+.1Le", 1.25L, -3.5L) != 14 ||
        strcmp(output, "1.250/-3.5e+00")) return 12;
    char text[4] = "abc";
    int length = printf("%s\n", text);
    text[0] = 'x';
    int (*print)(const char *, ...) = printf;
    int indirect = print("%s\n", text);
    text[1] = 'y';
    if (length != 4 || indirect != 4 || strcmp(text, "xyc")) return 13;
    return 0;
}
