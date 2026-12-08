#ifndef API_H
#define API_H
#ifdef WITH_DEPRECATION
#include "options.h"
#endif
typedef struct Box {
#ifdef DIFFERENT_LAYOUT
    long wide;
#endif
    int value;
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
int from_first_profile(void);
extern __attribute__((visibility("hidden"))) const int starting_value;
#endif

#if defined(WITH_EXTRA) && !defined(API_EXTRA)
#define API_EXTRA
/* The optional declaration can appear on a second inclusion. */
int second(Box *box);
#endif
