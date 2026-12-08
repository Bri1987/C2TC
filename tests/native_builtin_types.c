static long long signed_value(long long value) { return value; }
static unsigned long long unsigned_value(unsigned long long value) { return value; }
typedef char Letter;
struct Mark { char letter; };
static char choose_letter(char value, int take) {
    if (take) return value;
    else return 'z';
}
static int char_forward(Letter value) { goto done; done: return value; }

int main(void) {
    int plain = 3;
    int a = 3;
    short b = 4;
    long c = 5L;
    long long d = signed_value(9223372036854775807LL);
    unsigned long long e = unsigned_value(18446744073709551615ULL);
    signed char s = -8;
    unsigned char u = 255;
    unsigned short us = 65535;
    unsigned int ui = 4294967295U;
    unsigned long ul = 9UL;
    float f = 1.5f;
    double g = 2.5;
    _Bool truth = 1;
    int *alias = &a;
    *alias = 7;
    if (plain != 3 || a != 7 || b != 4 || c != 5L) return 1;
    if (d != 9223372036854775807LL || e != 18446744073709551615ULL) return 2;
    if (s != -8 || u != 255 || us != 65535 || ui != 4294967295U || ul != 9UL) return 3;
    if (f != 1.5f || g != 2.5 || !truth) return 4;
    char plain_char = 'A';
    Letter letter = 'B';
    struct Mark mark = {'k'};
    if (choose_letter(plain_char, 1) != 'A' || choose_letter(letter, 0) != 'z' ||
        char_forward(letter) != 'B' || mark.letter != 'k') return 5;
    return 0;
}
