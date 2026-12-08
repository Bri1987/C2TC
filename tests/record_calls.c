#include <stdarg.h>
typedef struct Packet { int count; int *pointer; int items[2]; } Packet;
struct Handler { Packet (*apply)(Packet, int); };
static Packet advance(Packet packet, int delta) {
    packet.count += delta;
    packet.items[0]++;
    *packet.pointer += delta;
    return packet;
}
static Packet tail(int count, ...) {
    va_list args;
    va_start(args, count);
    Packet first = va_arg(args, Packet);
    Packet last = va_arg(args, Packet);
    va_end(args);
    last.count += first.count;
    return last;
}
int main(void) {
    int value = 3;
    Packet first = {2, &value, {5, 6}};
    Packet (*call)(Packet, int) = advance;
    Packet next = call(first, 4);
    if (first.count != 2 || first.items[0] != 5 || next.count != 6 || next.items[0] != 6 || value != 7) return 1;
    if (advance(first, 0).count != 2) return 2;
    Packet result = tail(2, first, next);
    if (result.count != 8 || result.pointer != &value || result.items[1] != 6) return 3;
    struct Handler table = {advance}; struct Handler *handler = &table;
    handler->apply = advance;
    Packet invoked = handler->apply(first, 1);
    return invoked.count != 3 || invoked.items[0] != 6 || value != 8;
}
