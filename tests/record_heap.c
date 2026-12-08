#include <stdlib.h>
#include <stdarg.h>
struct Pair { int x, y; };
struct Packet { int value; int items[2]; struct Pair pair; };
static struct Packet *same(struct Packet *packet) { return packet; }
static void *erase_packet(struct Packet *packet) { return packet; }
static struct Packet *restore_packet(void *packet) { return packet; }
static struct Packet *take(int count, ...) {
    va_list args;
    va_start(args, count);
    struct Packet *packet = va_arg(args, struct Packet *);
    va_end(args);
    return packet;
}
int main(void) {
    struct Packet *packets = calloc(2, sizeof(struct Packet));
    if (!packets) return 1;
    packets[0].value = 3;
    packets[0].items[1] = 5;
    packets[0].pair.y = 7;
    struct Packet copy = packets[0];
    copy.value = 30;
    packets[1] = copy;
    struct Packet *next = packets + 1;
    if (next->value != 30 || next->items[1] != 5 || next->pair.y != 7 || next - packets != 1) return 2;
    struct Packet *(*call)(struct Packet *) = same;
    struct Packet *alias = call(take(1, restore_packet(erase_packet(packets))));
    alias->pair.x = 9;
    if (packets->pair.x != 9) return 3;
    free(packets);
    return 0;
}
