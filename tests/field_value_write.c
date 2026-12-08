#include <stdlib.h>

enum Phase { Idle, Ready };
struct Plain { int count; double ratio; };
struct Node { int value; };
struct Hooks { struct Node *(*identity)(struct Node *); };
struct Fields {
    int number;
    unsigned char small;
    _Bool flag;
    double fraction;
    enum Phase phase;
    void *state;
    struct Plain plain;
    struct Hooks hooks;
};
struct Outer { int prefix; struct Fields inner; };
static int lhs_calls, rhs_calls;
static struct Fields *global_parent;

static struct Node *identity(struct Node *node) { return node; }
/* Write-only first uses must still declare their field getters. */
static void initialize(struct Fields *parent, struct Plain value, struct Hooks hooks) {
    parent->number = 3;
    parent->small = 255;
    parent->flag = 4;
    parent->fraction = 1.5;
    parent->phase = Ready;
    parent->state = 0;
    parent->plain = value;
    parent->hooks = hooks;
}
static struct Fields *locate(struct Fields *parent) { ++lhs_calls; return parent; }
static int next(struct Fields *parent) {
    ++rhs_calls;
    parent->number = parent->number + 1;
    return parent->number + 10;
}
static unsigned char narrow(struct Fields *parent, int value) {
    return (parent->small = value);
}
static struct Plain assign_plain(struct Fields *parent, struct Plain value) {
    return (parent->plain = value);
}
static void assign_global(int value) { global_parent->number = value; }
static int local_record(void) {
    enum LocalState { LocalIdle, LocalReady };
    struct Local { int count; enum LocalState state; };
    struct Local value = {0};
    struct Local *parent = &value;
    /* Native local types stay in scope; no file-scope getter may mention them. */
    parent->count = 19;
    parent->state = LocalReady;
    return value.count != 19 || value.state != LocalReady;
}
static int exercise(struct Fields *parent) {
    struct Plain plain = {7, 2.5};
    struct Hooks hooks = {identity};
    struct Node node = {9};
    initialize(parent, plain, hooks);
    if (parent->number != 3 || parent->small != 255 || !parent->flag ||
        parent->fraction != 1.5 || parent->phase != Ready || parent->state ||
        parent->plain.count != 7 || parent->plain.ratio != 2.5 ||
        parent->hooks.identity(&node) != &node) return 1;
    /* RHS mutations finish before the field borrows its parent. */
    int lhs_before = lhs_calls, rhs_before = rhs_calls;
    int written = (locate(parent)->number = next(parent));
    if (lhs_calls != lhs_before + 1 || rhs_calls != rhs_before + 1 ||
        written != 14 || parent->number != 14) return 2;
    if (narrow(parent, 258) != 2 || parent->small != 2) return 3;
    int flag = (parent->flag = 9);
    enum Phase phase = (parent->phase = Idle);
    double fraction = (parent->fraction = parent->fraction + 2);
    if (flag != 1 || phase != Idle || fraction != 3.5) return 4;
    void *erased = (parent->state = &node);
    if (erased != &node || parent->state != &node) return 5;
    parent->state = parent->state;
    if (parent->state != &node) return 6;
    parent->state = 0;
    plain.count = 12;
    struct Plain copy = assign_plain(parent, plain);
    parent->plain.count = 15;
    if (copy.count != 12 || parent->plain.count != 15 || plain.count != 12) return 7;
    /* Taking the receiver's address exercises the pointer-slot path. */
    struct Fields **slot = &parent;
    (*slot)->number = 21;
    if (parent->number != 21) return 8;
    global_parent = parent;
    assign_global(23);
    global_parent = 0;
    if (parent->number != 23) return 9;
    if (((parent->number = 24), parent->number) != 24) return 10;
    return 0;
}

int main(void) {
    struct Fields local = {0};
    if (exercise(&local)) return 1;
    struct Outer outer = {0};
    struct Outer *envelope = &outer;
    envelope->inner.number = 19;
    if (outer.inner.number != 19 || exercise(&outer.inner)) return 2;
    struct Fields *heap = calloc(1, sizeof(*heap));
    if (!heap || exercise(heap)) return 3;
    free(heap);
    struct Fields array[2] = {{0}, {0}};
    struct Fields *elements = array;
    int index = 0;
    elements[index++].number = 31;
    if (index != 1 || array[0].number != 31 || array[1].number != 0) return 4;
    if (local_record()) return 5;
    return lhs_calls != 3 || rhs_calls != 3;
}
