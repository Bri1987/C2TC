#include <stdlib.h>

int output_slots(const char *, char **, char **, char **);
int owned_slots(char **, char **);
void incompatible_slots(char **, char **);

struct Outputs { unsigned char *first, *second; };
struct Layout { char *array[2]; char *p, *q, *r, *tail; };

int main(int argc, char **argv) {
    char text[] = "abcd";
    char *a = 0, *b = 0, *c = 0;
    /* Invalid contracts are target-only checks; never run these in native C. */
    if (argc > 1 && argv[1][0] == 'x') {
        incompatible_slots(&a, &a);
        return 30;
    }
    if (argc > 1 && argv[1][0] == 'r') {
        owned_slots(0, &a);
        return 31;
    }
    if (argc == 1 || argv[1][0] == 'n') {
        int mask = output_slots(text, 0, &b, 0);
        if (mask != 5 || b != text + 2) return 10;
        if (argc > 1) return 0;
    }
    if (argc == 1 || argv[1][0] == 'o') {
        if (owned_slots(&a, &a) != 1 || !a || a[0] != 'x') return 20;
        free(a);
        if (owned_slots(&a, &b) != 0 || !a || !b || a == b) return 21;
        free(a);
        free(b);
        if (argc > 1) return 0;
    }
    if (output_slots(text, &a, &b, &c) != 0 ||
        a != text + 1 || b != text + 2 || c != text + 3) return 1;
    if (output_slots(text, &a, &a, &a) != 24 || a != text + 1) return 2;
    if (output_slots(text, &a, &b, &b) != 16 ||
        a != text + 1 || b != text + 2) return 3;
    struct Outputs out = {0, 0};
    if (output_slots(text, (char **)&out.first, (char **)&out.second,
                     (char **)&out.first) != 0 ||
        out.first != (unsigned char *)text + 1 ||
        out.second != (unsigned char *)text + 2) return 4;
    unsigned char *slots[2] = {0, 0};
    int index = 0;
    if (output_slots(text, (char **)&slots[index++], (char **)&slots[1],
                     (char **)&slots[0]) != 0 || index != 1 ||
        slots[0] != (unsigned char *)text + 1 ||
        slots[1] != (unsigned char *)text + 2) return 5;
    /* Source pointer width differs from sizeof(Ptr<char>) in the target. */
    struct Layout layout = {{0, 0}, 0, 0, 0, 0};
    if (output_slots(text, &layout.array[1], &layout.tail, &layout.tail) != 16 ||
        layout.array[1] != text + 1 || layout.tail != text + 2) return 6;
    return 0;
}
