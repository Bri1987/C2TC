#include <stddef.h>
#include <stdlib.h>

struct Node { struct Node *child; void *state; int value; };
struct Envelope { int prefix; struct Node nested; };
static struct Node global;
static int calls;

static struct Node *locate(struct Node *node) { ++calls; return node; }
static int clear(struct Node *node) { node->child = NULL; return 1; }
static int global_test(void) { return global.child != NULL; }
static int static_test(struct Node *child) {
    static struct Node node;
    node.child = child;
    return !!node.child;
}
static struct Node temporary(struct Node *child) {
    struct Node result = {child, NULL, 0};
    return result;
}

int main(void) {
    struct Node leaf = {0}, node = {&leaf, &leaf, 0};
    struct Node *parent = &node;
    /* Equality, negation, conditions and pointer-to-bool conversions. */
    if (!parent->child || parent->child == NULL || NULL == parent->child) return 1;
    if (!(parent->child != NULL) || !(NULL != parent->child)) return 2;
    const struct Node *readonly = parent;
    if (!readonly->child || readonly->child == NULL) return 17;
    _Bool present = parent->child;
    if (!present || !parent->state || parent->state == NULL) return 3;
    if (locate(parent)->child == NULL || calls != 1) return 4;
    /* No parent guard may survive into a following operand or branch body. */
    if (!(locate(parent)->child && clear(parent)) || calls != 2) return 5;
    if (parent->child) return 6;
    if (!parent->child) parent->child = &leaf;
    struct Node **slot = &parent;
    if (!(*slot)->child || !node.child) return 7;
    global.child = &leaf;
    if (!global_test() || !static_test(&leaf) || static_test(NULL)) return 8;
    global.child = NULL;
    if (global_test()) return 9;
    struct Envelope envelope = {0, {&leaf, NULL, 0}};
    struct Envelope *outer = &envelope;
    if (!outer->nested.child) return 10;
    struct Node nodes[2] = {{0}, {&leaf, NULL, 0}};
    struct Node *items = nodes;
    int index = 1;
    if (!items[index++].child || index != 2) return 11;
    struct Node *heap = calloc(1, sizeof(*heap));
    if (!heap || heap->child || heap->state) return 12;
    heap->child = &leaf;
    if (!heap->child) return 13;
    free(heap);
    /* Representation conversions and temporary records keep ordinary reads. */
    if ((void *)parent->child == NULL || !temporary(&leaf).child) return 14;
    union Choice { struct Node *pointer; int number; } choice;
    choice.pointer = &leaf;
    if (choice.pointer == NULL) return 15;
    struct Node *missing = NULL;
    if (missing && missing->child) return 16;
    return 0;
}
