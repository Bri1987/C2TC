#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct Mark {
    uint32_t start;
    uint32_t end;
    int next;
};

int main(void) {
    struct Mark *marks = calloc(2, sizeof(struct Mark));
    if (!marks)
        return 1;
    int value = 42;
    void *address = &value;
    memcpy(&marks[1], &address, sizeof address);
    marks[1].next = 7;
    struct Mark *mark = marks + 1;
    mark->next = 8;
    void *restored = NULL;
    memcpy(&restored, mark, sizeof restored);
    int bad = restored != address || *(int *)restored != 42 ||
              marks[0].next != 0 || mark->next != 8;
    free(marks);
    return bad;
}
