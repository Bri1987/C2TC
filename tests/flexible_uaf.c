#include <stdlib.h>
struct Packet { int length; int data[]; };
int main(void) { struct Packet *p = malloc(sizeof(struct Packet) + 2 * sizeof(int)); p->data[1] = 7; int *alias = p->data; free(p); return alias[1]; }
