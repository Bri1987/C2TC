#include <stdint.h>
int main(void) {
    int value = 7;
    uintptr_t address = (uintptr_t)&value;
    return address != 0;
}
