#include <stdlib.h>

extern char *getenv(const char *name);

typedef const char *Text(void);
static Text first_text, second_text;

typedef int Step(int);
static Step next;
static int early(int value), late(int value);

__attribute__((cold, nothrow)) static const char *first_text(void) { return "first"; }
static const char *second_text(void) { return "second"; }
static int next(int value) { return value + 1; }
static int early(int value) { return next(value); }
__attribute__((hot)) static int late(int value) { return early(value); }

int main(void) {
    extern int read_first(char *);
    Text *text = first_text;
    if (text()[0] != 'f' || second_text()[0] != 's')
        return 1;
    if (setenv("C2TC_TEST_PROTOTYPES", "42", 1))
        return 2;
    char *configured = getenv("C2TC_TEST_PROTOTYPES");
    return !configured || read_first(configured) != '4' || late(41) != 42;
}

int read_first(char *p) { return p[0]; }
