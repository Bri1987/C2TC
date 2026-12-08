#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct Handles { void *opaque; int *typed; };
static void *sentinel = (void *)(uintptr_t)-1;
static void *identity(void *pointer) { return pointer; }

int main(int argc, char **argv) {
    void *token = identity((void *)(uintptr_t)42);
    int *typed = (int *)token;
    char *bytes = (char *)typed;
    if (!token || token != (void *)(uintptr_t)42 || (uintptr_t)token != 42) return 1;
    if (!sentinel || (uintptr_t)sentinel != (uintptr_t)-1 || sentinel == token) return 2;
    if ((uintptr_t)typed != 42 || (uintptr_t)bytes != 42 || (void *)bytes != token) return 3;
    int **slots = (int **)token;
    void **erased = (void **)slots;
    if ((uintptr_t)erased != 42 || (int **)erased != slots) return 4;
    struct Handles source = {token, typed}, copy = {0};
    memcpy(&copy, &source, sizeof source);
    if (copy.opaque != token || copy.typed != typed) return 5;
    uintptr_t zero = 0;
    if ((void *)zero || (int *)zero || (uintptr_t)(void *)0) return 6;
    int value = 7;
    uintptr_t address = (uintptr_t)&value;
    int *restored = (int *)address;
    *restored = 9;
    if (value != 9 || restored == typed || (void *)restored == sentinel) return 7;
    if (argc > 1) {
        if (argv[1][0] == 'r') return *typed;
        if (argv[1][0] == 'w') { *typed = 1; return 90; }
        if (argv[1][0] == 'f') { free(token); return 90; }
        return 91;
    }
    return 0;
}
