#include <stdint.h>
int main(void) {
    uintptr_t address = 0;
    void *pointer = (void *)address;
    return pointer != 0;
}
