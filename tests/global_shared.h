#ifndef TEST_SHARED_H
#define TEST_SHARED_H
struct Shared { long value; int *target; };
struct GlobalLink { struct GlobalLink *peer; };
extern long total;
extern const unsigned limit;
extern int zeros[];
extern struct Shared shared;
extern struct GlobalLink left, right;
long *get_total(void);
int bump(void);
#endif
