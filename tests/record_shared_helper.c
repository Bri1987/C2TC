#include "record_shared.h"
struct Packet make_packet(int *pointer) {
    struct Packet packet = {3, pointer};
    return packet;
}
void change_packet(struct Packet *packet) { packet->value += *packet->pointer; }
