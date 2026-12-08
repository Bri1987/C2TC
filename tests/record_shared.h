struct Packet { int value; int *pointer; };
struct Packet make_packet(int *pointer);
void change_packet(struct Packet *packet);
