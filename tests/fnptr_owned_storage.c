struct Packet { int *value; };
typedef struct Packet (*Callback)(struct Packet, int);
struct Handlers { Callback items[2]; };

static struct Packet bump(struct Packet p, int n) { *p.value += n; return p; }
static Callback global = bump;
static Callback choose(Callback f) { Callback *slot = &f; return *slot; }
static struct Packet invoke(Callback f, struct Packet p, int n) { return f(p, n); }
static int *identity(int *p) { return p; }

int main(void) {
    int value = 1;
    struct Packet a = {&value};
    Callback rows[2][2] = {{bump, global}, {global, bump}};
    struct Handlers handlers = {{bump, choose(global)}};
    struct Handlers *parent = &handlers;
    Callback *slot = parent->items;
    slot[1] = choose(rows[1][0]);
    Callback selected = slot[1];
    struct Packet b = invoke(selected, a, 2);
    if (value != 3 || *b.value != 3) return 1;
    global = rows[0][1];
    struct Packet c = global(b, 3);
    static Callback local = bump;
    local = choose(global);
    struct Packet d = local(c, 4);
    struct Handlers copy = handlers;
    struct Packet e = copy.items[0](d, 1);
    int *(*identities[2])(int *) = {identity, identity};
    int *(**restored)(int *) = identities;
    int *alias = restored[1](&value);
    return value != 11 || *e.value != 11 || alias != &value || *alias != 11;
}
