#include "global_shared.h"
static long private_value = 3;
long total = 5;
struct GlobalLink left = { &right };
int main(void) {
    long *p = get_total();
    *p += private_value;
    zeros[2] = 4;
    int first = bump();
    int second = bump();
    return !(total == 8 && shared.value == 21 && *shared.target == 6 &&
             first == 13 && second == 21 && private_value == 3 && limit == 99 &&
             zeros[0] == 0 && zeros[1] == 0 &&
             left.peer == &right && left.peer->peer == &left);
}
