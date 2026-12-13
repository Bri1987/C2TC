#define PROVIDE_VALUE
#include "api.h"
#define WITH_EXTRA
#include "api.h"

int second(Box *box) {
    Transform fn = first;
    return fn(box->value);
}
