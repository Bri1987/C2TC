#include <stdlib.h>
#include <string.h>

typedef int (*Fn)(int);
struct Callback { Fn run; int *context; };
union CallbackBits { Fn run; unsigned char bytes[sizeof(Fn)]; };
static int increment(int x) { return x + 1; }
static int twice(int x) { return x * 2; }
static void *allocate(size_t size) { return malloc(size); }
static void release(void *memory) { free(memory); }
struct MemoryOps { void *(*allocate)(size_t); void (*release)(void *); };
union ReleaseBits { void (*release)(void *); unsigned char bytes[sizeof(void (*)(void *))]; };
static void use_release(union ReleaseBits *bits) { bits->release(allocate(8)); }

int main(int argc, char **argv) {
    int number = 19;
    struct Callback source = {increment, &number}, copy = {0};
    memset(&copy, 0, sizeof copy);
    if (copy.run || copy.context) return 1;
    memcpy(&copy, &source, sizeof copy);
    if (copy.run(6) != 7 || copy.context != &number) return 2;
    unsigned char saved[sizeof source];
    memcpy(saved + 3, (unsigned char *)&source + 3, sizeof source - 3);
    memcpy(saved, &source, 3);
    memset(&copy, 0, sizeof copy);
    memcpy(&copy, saved, sizeof copy);
    if (copy.run(4) != 5 || *copy.context != 19) return 3;

    void *(*allocator)(size_t) = allocate;
    struct Callback *rows = allocator(3 * sizeof *rows);
    rows[0] = source;
    rows[1] = (struct Callback){twice, &number};
    memmove(rows + 1, rows, 2 * sizeof *rows);
    if (rows[1].run(4) != 5 || rows[2].run(4) != 8) return 4;
    free(rows);

    Fn functions[2] = {increment, twice}, restored[2] = {0};
    memcpy(restored, functions, sizeof restored);
    if (restored[0](5) != 6 || restored[1](5) != 10) return 5;
    struct MemoryOps ops = {allocate, release}, copied_ops = {0};
    memcpy(&copied_ops, &ops, sizeof ops);
    copied_ops.release(copied_ops.allocate(8));
    void (*releases[2])(void *) = {release, release}, (*copied_releases[2])(void *) = {0};
    memcpy(copied_releases, releases, sizeof releases);
    copied_releases[1](allocate(16));
    union ReleaseBits release_bits = {.release = release}, release_copy = {0};
    memcpy(&release_copy, &release_bits, sizeof release_bits);
    release_copy.release(allocate(8));
    use_release(&release_copy);
    union CallbackBits first = {.run = twice}, second = {0};
    memcpy(&second, &first, sizeof second);
    if (second.run(7) != 14) return 6;
    memset(&second, 0, sizeof second);
    if (second.run) return 7;

    Fn output = 0;
    unsigned char bytes[sizeof(Fn)];
    memcpy(bytes, &functions[0], sizeof bytes);
    if (argc > 1) {
        if (argv[1][0] == 'f') memset(bytes, 255, sizeof bytes);
        if (argv[1][0] == 's') {
            double (*wrong)(double) = 0;
            memcpy(&wrong, bytes, sizeof wrong);
            return wrong(1.0) != 0;
        }
        if (argv[1][0] == 'd') memcpy(bytes, &source.context, sizeof bytes);
        if (argv[1][0] == 'r') {
            int *wrong = 0;
            memcpy(&wrong, bytes, sizeof wrong);
            return *wrong;
        }
        if (argv[1][0] == 'p') { unsigned char same = bytes[0]; bytes[0] = same; }
        if (argv[1][0] == 'o') memcpy(bytes, functions + 1, 2 * sizeof(Fn));
        if (argv[1][0] == 'm') memcpy(bytes, &functions[1], sizeof(Fn) / 2);
        if (argv[1][0] == 'n') memset(bytes, 0, sizeof bytes);
        memcpy(&output, bytes, sizeof output);
        return output(1);
    }
    memcpy(&output, bytes, sizeof output);
    return output(8) != 9;
}
