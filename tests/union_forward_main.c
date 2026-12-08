#include "union_forward.h"
int main(void) {
    union Hidden *value = make_hidden(17);
    if (!value) return 1;
    int result = read_hidden(value);
    destroy_hidden(value);
    return result != 17;
}
