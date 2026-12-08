#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <wchar.h>

int main(void) {
    const char *inputs[] = {"", " ", "x", "0", "-", "+", "12x", "  -17!", "0x", "077", "09", "1e+", "nan", "inf", "12/34"};
    const char *integers[] = {"%d%n", "%i%n", "%2d%n", " %d%n", "x%d%n", "%*d%d%n", "%d %n", "%d/%d%n"};
    const char *floats[] = {"%lf%n", "%3lf%n", "%la%n"};
    for (unsigned i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        for (unsigned j = 0; j < sizeof(integers) / sizeof(integers[0]); ++j) {
            int a = 91, b = 92, n = 93;
            int rc = sscanf(inputs[i], integers[j], &a, &b, &n);
            printf("i %u %u %d %d %d %d\n", i, j, rc, a, b, n);
        }
        for (unsigned j = 0; j < sizeof(floats) / sizeof(floats[0]); ++j) {
            double value = 9.5; int n = 91;
            int rc = sscanf(inputs[i], floats[j], &value, &n);
            printf("f %u %u %d %a %d\n", i, j, rc, value, n);
        }
    }
    const char *words[] = {"", " ", "a", "abc!", "ab x", "]--a", " x", "A\xff", "\xc3\xa9Z"};
    const char *formats[] = {"%s%n", "%2c%n", "%[a-z]%n", "%[^ ]%n", "%[]-]%n", "%*s%c%n"};
    for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        for (unsigned j = 0; j < sizeof(formats) / sizeof(formats[0]); ++j) {
            char text[12];
            for (unsigned k = 0; k < sizeof text; ++k) text[k] = '~';
            int n = 91;
            int rc = sscanf(words[i], formats[j], text, &n);
            printf("s %u %u %d %d", i, j, rc, n);
            for (unsigned k = 0; k < sizeof text; ++k) printf(" %u", (unsigned char)text[k]);
            printf("\n");
        }
    }
    const char *locales[] = {"C", "C.UTF-8", "en_US.UTF-8"};
    const char *wide_formats[] = {"%ls%n", "%3lc%n", "%l[abc]%n"};
    for (unsigned l = 0; l < sizeof(locales) / sizeof(locales[0]); ++l) {
        if (!setlocale(LC_CTYPE, locales[l])) { printf("locale %u unavailable\n", l); continue; }
        wchar_t first[8] = {0}, second[8] = {0};
        int before = -1, after = -1; char tail = '?';
        int rc = sscanf("abcxyz!", "%l[abc]%n%l[xyz]%n%c", first, &before, second, &after, &tail);
        printf("chain %u %d %d %d %d %d %d\n", l, rc, before, after,
               (int)first[2], (int)second[2], (int)tail);
        for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
            for (unsigned j = 0; j < sizeof(wide_formats) / sizeof(wide_formats[0]); ++j) {
                wchar_t text[12];
                for (unsigned k = 0; k < 12; ++k) text[k] = 1234;
                int n = 91;
                errno = 81;
                int rc = sscanf(words[i], wide_formats[j], text, &n);
                printf("w %u %u %u %d %d %d", l, i, j, rc, n, errno);
                for (unsigned k = 0; k < 12; ++k) printf(" %u", (unsigned)text[k]);
                printf("\n");
            }
        }
    }
    return setlocale(LC_CTYPE, "C") == NULL;
}
