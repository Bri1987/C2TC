#include <stddef.h>
#define SOURCE_ASSERT(c, text) _Static_assert(c, text)
static int calculate(void) {
    enum { Count = 4 };
    typedef struct { int values[Count]; } Group;
    SOURCE_ASSERT(sizeof(Group) == Count * sizeof(int), "local assertion payload");
    _Static_assert(_Alignof(Group) == _Alignof(int), "alignment assertion payload");
    Group group = {{1, 2, 3, 4}};
    Group *pointer = &group;
    {
        typedef struct { long long value; } Other;
        _Static_assert(sizeof(Other) == sizeof(long long), "block assertion payload");
        pointer->values[2] = 30;
    }
    for (int i = 0; i < Count; ++i) {
        _Static_assert(Count == 4, "loop assertion payload");
        if (i != 2) pointer->values[i] += 1;
    }
    return group.values[0] + group.values[2];
}

#ifndef NDEBUG
#define NDEBUG
#endif
#include <assert.h>
static int disabled_assert(void) {
    int count = 0;
    assert(++count == 1 && only_needed_when_assertions_are_enabled());
    return count;
}

#undef NDEBUG
#include <assert.h>
static int enabled_assert(void) {
    int count = 0;
    assert(++count == 1);
    return count;
}

int main(void) {
    return calculate() != 32 || disabled_assert() != 0 || enabled_assert() != 1;
}
