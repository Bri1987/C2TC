#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

// C 类型打印与目标类型名称。

#include "converter2/support.h"

namespace cpp2rust::converter2 {
class Printer {
public:
  explicit Printer(Names &names) : ctx_(names.context()), names_(names) {}
  std::string ToString(clang::QualType type);

private:
  clang::ASTContext &ctx_;
  Names &names_;
};
} // namespace cpp2rust::converter2
