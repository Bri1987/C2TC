#include <stdlib.h>

struct Node { struct Node *child; int id; };
struct Envelope { int prefix; struct Node nested; };
static int calls;
static struct Node *global_parent;

/* A write-only first use must declare its getter before this function. */
static void replace(struct Node *item, struct Node *head) { item->child = head; }
static struct Node *rhs(struct Node *item, struct Node *head) {
    ++calls;
    ++item->id;
    return head;
}
static struct Node *locate(struct Node *item) { ++calls; return item; }
static void replace_global(struct Node *head) { global_parent->child = head; }
/* The field write must preserve the pointer-valued assignment result. */
static struct Node *replace_result(struct Node *item, struct Node *head) {
    return (item->child = head);
}
static int check(struct Node *item, struct Node *head) {
    struct Node *alias = item;
    item->child = rhs(item, head);
    if (alias->child != head || item->id != 1) return 1;
    item->child = item->child;
    if (item->child != head) return 2;
    locate(alias)->child = rhs(item, item);
    if (item->child != item || item->id != 2) return 3;
    /* Taking the address boxes the receiver's pointer slot. */
    struct Node **slot = &item;
    (*slot)->child = head;
    if (alias->child != head) return 4;
    global_parent = alias;
    replace_global(head);
    global_parent = 0;
    if (replace_result(alias, head) != head || alias->child != head) return 5;
    (void)(alias->child = 0);
    return alias->child != 0;
}
int main(void) {
    struct Node object = {0}, head = {0};
    replace(&object, &head);
    if (object.child != &head || check(&object, &head)) return 1;
    struct Envelope envelope = {0};
    struct Envelope *outer = &envelope;
    outer->nested.child = &head;
    if (envelope.nested.child != &head || check(&envelope.nested, &head)) return 2;
    struct Node nodes[2] = {{0}, {0}};
    struct Node *items = nodes;
    items[1].child = &head;
    if (nodes[1].child != &head || check(&nodes[1], &head)) return 3;
    struct Node *heap = calloc(1, sizeof(*heap));
    if (!heap || check(heap, &head)) return 4;
    free(heap);
    /* A local record's helper must follow its hoisted definition. */
    struct Local { struct Node *pointer; } local = {0};
    struct Local *local_parent = &local;
    local_parent->pointer = &head;
    if (local.pointer != &head) return 5;
    return calls != 12;
}
