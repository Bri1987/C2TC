struct Packet { int length; int data[]; };
int main(void) { struct Packet p = {1}; return p.data[0]; }
