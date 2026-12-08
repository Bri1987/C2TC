// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

// The converter replays system headers after expanding the input's macros.
// Keep declarations stable while applying NDEBUG to each assert expansion.
#pragma push_macro("NDEBUG")
#undef NDEBUG
#include_next <assert.h>
#pragma pop_macro("NDEBUG")

#ifdef __cplusplus
#ifndef CPP2RUST_ASSERT_FAIL_DEFINED
#define CPP2RUST_ASSERT_FAIL_DEFINED
constexpr bool cpp2rust_assert_fail(bool condition) {
  if (!condition) {
    __builtin_trap();
  }
  return false;
}
#endif // CPP2RUST_ASSERT_FAIL_DEFINED
#else
#include <stdbool.h>
bool cpp2rust_assert_fail(bool condition) __attribute__((noreturn));
#endif // __cplusplus

#undef assert
#ifdef NDEBUG
#define assert(expr) ((void)0)
#elif defined(__cplusplus)
#define assert(expr) cpp2rust_assert_fail(static_cast<bool>(expr))
#else
#define assert(expr) cpp2rust_assert_fail(expr)
#endif
