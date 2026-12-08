// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/printer.h"

#include <llvm/Support/raw_ostream.h>

namespace cpp2rust::converter2 {

std::string Printer::ToString(clang::QualType type) {
  if (auto *tag = type->getAsTagDecl();
      tag &&
      (!tag->getIdentifier() || tag->getDeclContext()->isFunctionOrMethod()))
    return names_.GetName(tag);

  clang::PrintingPolicy policy(ctx_.getLangOpts());
  policy.Bool = true;
  policy.SuppressTagKeyword = true;
  policy.SuppressScope = false;
  policy.FullyQualifiedName = true;
  policy.SuppressUnwrittenScope = true;
  policy.UsePreferredNames = true;
  std::string text;
  llvm::raw_string_ostream os(text);
  type.getCanonicalType().getUnqualifiedType().getDesugaredType(ctx_).print(
      os, policy);
  return text;
}

} // namespace cpp2rust::converter2
