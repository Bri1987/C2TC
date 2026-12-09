#include <stdio.h>

int checked_value(int value);

int main(void) {
    puts("checked");
    return checked_value(37) != 42;
}
