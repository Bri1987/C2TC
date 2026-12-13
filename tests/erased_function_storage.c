#include <stdint.h>
#include <string.h>

typedef int (*Callback)(int);
typedef int (*WrongCallback)(long);
union Slot { double previous; void *erased; };
struct Holder { union Slot slot; };

static int twice(int value) { return 2 * value; }
static void store(struct Holder *holder, Callback callback) {
    holder->slot.erased = (void *)callback;
}

int main(int argc, char **argv) {
    (void)argv;
    struct Holder holder = { .slot = { .previous = 1.25 } };
    struct Holder copy = {0};
    store(&holder, twice);
    memcpy(&copy, &holder, sizeof copy);
    if (argc > 1) {
        WrongCallback wrong = (WrongCallback)copy.slot.erased;
        return wrong(21L);
    }
    Callback callback = (Callback)copy.slot.erased;
    void *sentinel = (void *)(uintptr_t)0xffffffffu;
    if (callback == sentinel || sentinel == callback ||
        callback != copy.slot.erased || copy.slot.erased != callback)
        return 2;
    uintptr_t address = (uintptr_t)callback;
    return callback(21) != 42 || address == 0 ||
           address != (uintptr_t)(Callback)twice ||
           (unsigned int)callback != (unsigned int)address ||
           (uintptr_t)(Callback)0 != 0;
}
