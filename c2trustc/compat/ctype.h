#pragma once

#include_next <ctype.h>

// Keep glibc's optimized C macros callable through the existing function rules.
#if defined(__GLIBC__) && defined(tolower)
#undef tolower
#define tolower(c) (tolower)(c)
#endif
#if defined(__GLIBC__) && defined(toupper)
#undef toupper
#define toupper(c) (toupper)(c)
#endif
