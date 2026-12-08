#include <stddef.h>
#include <string.h>

struct Block {
    unsigned short tag;
    unsigned short words[3];
};

int main(void) {
    struct Block input = {8, {11, 13, 17}};
    unsigned char bytes[sizeof input];
    unsigned char *object = (unsigned char *)&input;
    memcpy(bytes, object, sizeof bytes);
    struct Block output = {0};
    memcpy((unsigned char *)&output, bytes, sizeof bytes);
    unsigned short *middle = (unsigned short *)((unsigned char *)&output
                                                + offsetof(struct Block, words));
    unsigned short *tag = &output.tag;
    return *tag != 8 || output.words[0] != 11 ||
           middle[1] != 13 || output.words[2] != 17;
}
