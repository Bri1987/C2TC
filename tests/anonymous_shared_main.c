static int earlier(int x) { static int count; return x + count++; }
#include "anonymous_shared.h"
int main(void) {
    SharedAnon value = {1, 2, {3, 4}};
    int *y = &value.y;
    if (earlier(0) != 0 || shared_update(&value) != 12) return 1;
    return *y != 12 || value.items[1] != 40;
}
