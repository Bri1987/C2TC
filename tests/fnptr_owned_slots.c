struct Packet { int *value; };
typedef struct Packet (*Callback)(struct Packet, int);
static struct Packet bump(struct Packet p, int n) { *p.value += n; return p; }
int main(void) {
    int value = 1;
    struct Packet a = {&value};
    Callback functions[2] = {bump, bump};
    Callback *slot = functions;
    Callback local = slot[0];
    struct Packet b = local(a, 2);
    Callback *out = &local;
    *out = slot[1];
    struct Packet c = (*out)(b, 3);
    return value != 6 || *c.value != 6;
}
