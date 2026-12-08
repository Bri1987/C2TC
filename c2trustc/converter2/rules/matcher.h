#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/TemplateBase.h>

#include <utility>
#include <vector>

namespace cpp2rust::converter2::Matcher {
using Bindings = std::vector<clang::TemplateArgument>;

template <typename Rule> using Match = std::pair<Rule *, Bindings>;

} // namespace cpp2rust::converter2::Matcher
