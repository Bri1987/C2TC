/* Independent statements and value-producing expressions share checked accesses.
 * Keep comma/conditional/loop sequencing, discarded owning values and varargs. */
#include <stdarg.h>

struct Counter { int value; int *alias; };

static void set(int *p, int value) { *p = value; }
static int next(int *p) { return *p + 1; }
static int *identity(int *p) { return p; }

static int tail(int count, ...) {
    va_list args;
    va_start(args, count);
    (void)va_arg(args, int);
    int value = va_arg(args, int);
    va_end(args);
    return value;
}

int main(void) {
    int value = 1;
    int *p = &value;
    *p += 2;
    ((*p)++);
    (void)(++*p);
    if (value != 5) return 1;

    int old = (*p)++;
    int current = ++*p;
    int assigned = (*p = 9);
    if (old != 5 || current != 7 || assigned != 9 || value != 9) return 2;

    int chosen = old == 5 ? (*p += 3) : (*p = 100);
    if (chosen != 12 || value != 12) return 3;
    old == 5 ? (*p = 14) : (*p = 100);
    (*p = 15, (*p)++);
    if (value != 16) return 4;

    int comma = (*p = 17, (*p)++);
    int block = ({ *p += 2; *p; });
    ({ *p += 1; });
    if (comma != 17 || block != 20 || value != 21) return 5;

    if (0 && (*p)++) return 6;
    if (!(1 || (*p)++)) return 7;
    if (value != 21) return 8;

    for (int i = 0; i < 3; (*p)++) {
        if (i++ == 1) continue;
    }
    if (value != 24) return 9;
    for (int i = 0; i < 2; i++, (*p)++) {}
    if (value != 26) return 10;
    for (*p = 1; *p < 3; (*p)++) {}
    if (value != 3) return 11;

    int i = 0, sum = 0;
    for (i = 0; i < 3; i++, sum += i) {}
    if (sum != 6) return 12;

    struct Counter counter = {1, p};
    struct Counter *record = &counter;
    record->alias = p;
    record->value++;
    (record->value += 2);
    if (counter.value != 4 || counter.alias != p) return 13;

    int (*call)(int *) = next;
    void (*change)(int *, int) = set;
    call(p);
    change(p, 8);
    identity(p); /* Discard a Ptr result without consuming the pointed-to int. */
    old ? set(p, 9) : set(p, 100);
    if (value != 9 || tail(2, 3, 11) != 11) return 14;
    int nested = (change(p, 10), next(p));
    int cast = ((void)call(p), *p);
    if (nested != 11 || cast != 10) return 15;
    if (0 && (change(p, 100), 1)) return 16;
    if (1 || (change(p, 100), 1)) {}
    if (value != 10) return 17;
    tail(2, 3, 12);
    int native_block = ({ int n = 3; n++; });
    if (native_block != 3) return 18;
    return 0;
}
