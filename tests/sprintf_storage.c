#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Packet { char text[16]; int *pointer; };
static int calls;
static int once(void) { ++calls; return 7; }

int main(int argc, char **argv) {
    char text[16] = "keep:";
    if (sprintf(text + 5, "%s/%d", "ok", once()) != 4 ||
        strcmp(text, "keep:ok/7") || calls != 1) return 1;
    unsigned char bytes[32] = {1, 2, 3};
    if (sprintf((char *)bytes + 3, "%04x", 42) != 4 ||
        strcmp((char *)bytes + 3, "002a") || bytes[2] != 3) return 2;
    signed char suffix[] = "tail";
    if (sprintf(text, "%s/%s", bytes + 3, suffix) != 9 ||
        strcmp(text, "002a/tail")) return 7;
    int number = 9;
    struct Packet packet = {{0}, &number};
    if (sprintf((char *)&packet, "%s", "prefix") != 6 ||
        strcmp(packet.text, "prefix") || *packet.pointer != 9) return 3;
    char rows[2][16] = {{0}};
    if (sprintf(rows[1] + 4, "%d", 12) != 2 || strcmp(rows[1] + 4, "12")) return 4;
    char *heap = malloc(8);
    if (sprintf(heap + 6, "%c", 'z') != 1 || strcmp(heap + 6, "z")) return 5;
    if (sprintf(heap + 7, "%s", "") != 0 || heap[7]) return 6;
    free(heap);
    char *allocated = NULL;
    if (asprintf(&allocated, "%cX", 0) != 2 || !allocated) return 8;
    if (argc > 1 && argv[1][0] == 'l') return 0;
    int valid = memcmp(allocated, "\0X", 3) == 0;
    free(allocated);
    if (!valid) return 9;
    if (argc > 1) {
        if (argv[1][0] == 'o') sprintf(text + 15, "%s", "xy");
        if (argv[1][0] == 'e') sprintf(text + 16, "%s", "");
        if (argv[1][0] == 'u') sprintf(heap, "%s", "x");
        if (argv[1][0] == 'n') sprintf(NULL, "%s", "");
        return 90;
    }
    return 0;
}
