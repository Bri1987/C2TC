#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int check_math(void) {
    double infinity = 1.0 / 0.0;
    double nan = 0.0 / 0.0;
    if (fabs(-3.5) != 3.5 || fabsf(-2.5f) != 2.5f) return 1;
    long double wide = 0x1.000000000000001p0L;
    if (fabsl(-wide) != wide) return 2;
    if (!(1.0 / fabs(-0.0) > 0.0) || !(1.0f / fabsf(-0.0f) > 0.0f) ||
        !(1.0L / fabsl(-0.0L) > 0.0L)) return 3;
    if (!isnan((float)nan) || !isnan(nan) || !isnan((long double)nan)) return 4;
    if (!isnan(fabs(nan)) || isnan(3.0) || isnan(infinity)) return 5;
    if (!isinf((float)infinity) || !isinf(-infinity) ||
        !isinf((long double)infinity) || isinf(nan) || isinf(3.0)) return 6;
    double (*absolute)(double) = fabs;
    if (absolute != &fabs || absolute(-4.5) != 4.5) return 7;
    int exponent = 0;
    if (frexp(-40.0, &exponent) != -0.625 || exponent != 6) return 8;
    double (*fraction)(double, int *) = frexp;
    if (fraction(0.25, &exponent) != 0.5 || exponent != -1) return 9;
    double integral = 1.0;
    double (*split)(double, double *) = modf;
    if (split(-12.25, &integral) != -0.25 || integral != -12.0) return 27;
    if (!signbit(modf(-0.0, &integral)) || !signbit(integral)) return 28;
    return 0;
}

static int check_strtod(void) {
    char input[] = "12.5rest";
    char *end = NULL;
    errno = 73;
    if (strtod(input, &end) != 12.5 || errno != 73 ||
        end != input + 4 || strcmp(end, "rest")) return 10;
    end[0] = 'R';
    if (input[4] != 'R') return 11;
    const char *invalid = "xyz";
    if (strtod(invalid, &end) != 0.0 || end != invalid) return 12;
    const char *complete = "5";
    if (strtod(complete, &end) != 5.0 || end != complete + 1 || *end != 0) return 13;
    if (strtod("2.5", NULL) != 2.5) return 14;
    double (*parse)(const char *, char **) = strtod;
    if (parse != &strtod || parse(input, &end) != 12.5 || end != input + 4) return 15;
    errno = 0;
    double overflow = strtod("1e9999", &end);
    if (!isinf(overflow) || errno != ERANGE || *end != 0) return 16;
    unsigned char bytes[] = "3.25tail";
    unsigned char *after = NULL;
    if (strtod((const char *)bytes, (char **)&after) != 3.25 ||
        after != bytes + 4 || *after != 't') return 17;
    *after = 'T';
    if (bytes[4] != 'T') return 18;
    return 0;
}

static int check_strtol(void) {
    char input[] = "7f!";
    char *end = NULL;
    errno = 73;
    if (strtol(input, &end, 16) != 127 || errno != 73 ||
        end != input + 2 || *end != '!') return 20;
    if (strtol("12", NULL, 10) != 12) return 21;
    errno = 0;
    long overflow = strtol("9999999999999999999999999999999999999999", &end, 10);
    if (overflow != LONG_MAX || errno != ERANGE || *end != 0) return 22;

    char wide[] = "-0x123456789rest";
    errno = 73;
    if (strtoll(wide, &end, 0) != -0x123456789LL ||
        end != wide + 12 || strcmp(end, "rest") || errno != 73) return 23;
    *end = 'R';
    if (wide[12] != 'R') return 24;
    if (strtoull("ffffffffffffffff", NULL, 16) != 0xffffffffffffffffULL) return 25;
    errno = 0;
    unsigned long long large = strtoull("9999999999999999999999999999999999", &end, 10);
    if (large != ULLONG_MAX || errno != ERANGE || *end != 0) return 26;
    return 0;
}

int main(void) {
    int result = check_math();
    if (result) return result;
    result = check_strtod();
    return result ? result : check_strtol();
}
