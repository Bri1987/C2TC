struct Packet { int *value; };
typedef struct Packet (*Callback)(struct Packet, int);
static struct Packet bump(struct Packet p, int n) { *p.value += n; return p; }
static Callback *escaped(void) { Callback local = bump; return &local; }

int main(int argc, char **argv) {
    int value = 1;
    struct Packet a = {&value};
    Callback functions[2] = {bump, bump};
    Callback *slot = argc == 2 ? 0 : argc == 3 ? escaped() : functions;
    if (argc == 4) slot += 2;
    struct Packet b = slot[0](a, 2);
    return value != 3 || *b.value != 3;
}
