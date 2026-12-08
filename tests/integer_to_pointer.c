#include <stdint.h>
int main(void) {
    uintptr_t address = 0;
    int *pointer = (int *)address;
    return pointer != 0;
}
