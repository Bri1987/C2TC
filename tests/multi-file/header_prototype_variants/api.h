#include <stdlib.h>
#ifndef API_H
#define API_H

typedef int (*Transform)(int);
#ifdef WITH_DEPRECATION
#include "options.h"
#endif
#if defined(WITH_DEPRECATION)
#define API_VALUE_TYPE int
#elif 1 && \
      1 && \
      1
#define API_VALUE_TYPE int
#endif
typedef struct Box {
#ifdef DIFFERENT_LAYOUT
    long wide;
#endif
    API_VALUE_TYPE value;
} Box;

#ifdef WITH_DEPRECATION
API_OBSOLETE
#endif
#if defined(WITH_HIDDEN_VISIBILITY)
__attribute__((visibility("hidden")))
#elif defined(WITH_DEFAULT_VISIBILITY)
__attribute__((visibility("default")))
#endif
int first(int value);
#ifdef WITH_DEPRECATION
int increment(int value) { return value + 1; }
#else
int increment(int value);
#endif
int from_first_profile(void);
extern __attribute__((visibility("hidden"))) const int starting_value;
extern int optional_counter;
#ifdef PROVIDE_VALUE
const int starting_value = 41;
#endif
#endif

#if defined(WITH_EXTRA) && !defined(API_EXTRA)
#define API_EXTRA
/* The optional declaration can appear on a second inclusion. */
int second(Box *box);
#endif
