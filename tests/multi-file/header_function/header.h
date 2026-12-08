#pragma once

int helper(int x);

struct SharedValue { int data; };

#define DIAGNOSTIC(command) _Pragma(#command)
DIAGNOSTIC(GCC diagnostic push)
DIAGNOSTIC(GCC diagnostic ignored "-Wunused-function")

static inline int *value_field(struct SharedValue *value) {
    return &value->data;
}

DIAGNOSTIC(GCC diagnostic pop)
#undef DIAGNOSTIC
