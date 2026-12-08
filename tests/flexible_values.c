#include <stdlib.h>
#include <string.h>
#include <stddef.h>
struct Packet { int length; int data[]; };
struct Bytes { int length; char data[]; };
struct Padded { long long alignment; char marker; unsigned char data[]; };
static int read_header(struct Packet value) { return value.length; }
int main(void) {
    struct Packet first = {.length = 7}, second = {0}, third;
    second = first;
    memcpy(&third, &second, sizeof(third));
    if (second.length != 7 || third.length != 7 || read_header(first) != 7) return 1;
    struct Packet *p = &first;
    p->length = 20;
    if (first.length != 20 || second.length != 7) return 2;
    const char text[] = "hello";
    struct Bytes *bytes = malloc(sizeof(struct Bytes) + sizeof(text));
    bytes->length = sizeof(text);
    memcpy(bytes->data, text, sizeof(text));
    if (bytes->data[4] != 'o' || bytes->data[5] != 0) return 3;
    memmove(bytes->data + 1, bytes->data, 4);
    if (bytes->data[0] != 'h' || bytes->data[1] != 'h' || bytes->data[4] != 'l') return 4;
    free(bytes);
    struct Padded padded = {0}, padded_copy = {0};
    size_t capacity = sizeof(struct Padded) - offsetof(struct Padded, data);
    for (size_t i = 0; i < capacity; ++i) padded.data[i] = (unsigned char)(i + 1);
    memcpy(&padded_copy, &padded, sizeof(padded));
    for (size_t i = 0; i < capacity; ++i) if (padded_copy.data[i] != i + 1) return 5;
    return 0;
}
