#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum __attribute__((packed)) Tiny { TINY_ZERO, TINY_ONE = 1, TINY_MAX = 200 };
enum State { STATE_ZERO, STATE_MIN = -3, STATE_MAX = 7 };
typedef enum State State;
struct Config { enum Tiny tag; State state; int items[STATE_MAX]; };
enum SourceLayout {
    CONFIG_BYTES = sizeof(struct Config),
    NATIVE_SIZE_CHECK = 1 / (sizeof(State *) == sizeof(void *))
};
static State state = STATE_MIN;
static State next(State value) { return (State)(value + 1); }

typedef struct Handler Handler;
struct Handler { State (*next)(State); };
typedef struct Context *ContextPtr;
struct Context {
    enum { EMPTY, READY } status;
    int *value;
};

int main(int argc, char **argv) {
    (void)argv;
    if (!__builtin_constant_p(1 + 1) || __builtin_constant_p(argc) ||
        __builtin_constant_p(++argc) || argc != 1)
        return 4;
    struct Config source = {TINY_MAX, STATE_MIN, {1, 2}}, copy = {0};
    if (sizeof(enum Tiny) != 1 || sizeof(source) != CONFIG_BYTES ||
        NATIVE_SIZE_CHECK != 1 || source.items[1] != 2) return 1;
    memcpy(&copy, &source, sizeof(source));
    if (copy.tag != TINY_MAX || copy.state != STATE_MIN) return 2;
    State (*call)(State) = next;
    state = call(state);
    State *p = &copy.state;
    ++*p;
    if (state != -2 || copy.state != -2) return 3;
    enum Tiny *tag = &copy.tag;
    *tag = TINY_ONE;
    printf("%s:%d\n", copy.tag ? "tagged" : "empty", (int)copy.tag);
    Handler handler = {next}, handler_copy = {0};
    memcpy(&handler_copy, &handler, sizeof(handler));
    if (handler_copy.next(STATE_ZERO) != 1) return 5;
    int value = 11;
    struct Context context = {READY, &value}, context_copy = {0};
    memcpy(&context_copy, &context, sizeof(context));
    ContextPtr checked = &context_copy;
    if (checked->status != READY || *checked->value != 11) return 6;
    return copy.tag != TINY_ONE || source.tag != TINY_MAX;
}
