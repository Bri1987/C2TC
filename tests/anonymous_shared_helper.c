#include "anonymous_shared.h"
int shared_update(SharedAnon *p) { p->y += 10; p->items[1] = 40; return p->y; }
