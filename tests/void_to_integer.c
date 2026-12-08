#include <stdint.h>
int main(void) {
    int value = 7;
    void *pointer = &value;
    uintptr_t address = (uintptr_t)pointer;
    return address != 0;
}
