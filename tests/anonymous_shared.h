#ifndef ANONYMOUS_SHARED_H
#define ANONYMOUS_SHARED_H
typedef struct { struct { int x, y; }; int items[2]; } SharedAnon;
int shared_update(SharedAnon *p);
#endif
