#pragma once

#include <clang/Basic/SourceLocation.h>
#include <llvm/Support/Error.h>

#include "c2trustc_lib.h"

namespace cpp2rust::converter2 {
class RuleRegistry;
class Source;
class Names;
class TrustCFiles;

llvm::Expected<std::string> ConvertUnit(const RuleRegistry &rules,
                                        const Source &source,
                                        clang::FileID input, Names &names);
llvm::Expected<TrustCOutputs> ConvertFiles(const RuleRegistry &rules,
                                           const Source &source,
                                           clang::FileID input, Names &names,
                                           const TrustCFiles &layout);
} // namespace cpp2rust::converter2
