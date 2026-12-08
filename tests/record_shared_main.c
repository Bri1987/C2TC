#include "record_shared.h"
int main(void) {
    int external = 7;
    struct Packet packet = make_packet(&external);
    int *field = &packet.value;
    change_packet(&packet);
    return *field != 10 || packet.pointer != &external;
}
