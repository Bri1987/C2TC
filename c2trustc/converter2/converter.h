#pragma once

#include <clang/Basic/SourceLocation.h>
#include <llvm/Support/Error.h>

#include <set>
#include <string>
#include <utility>

#include "c2trustc_lib.h"

namespace cpp2rust::converter2 {
class RuleRegistry;
class Source;
class Names;
class TrustCFiles;

// File-scope tag names have already been disambiguated by UnitComposition.
// A shared header must provide the methods needed by all its consumers.
struct SharedHeaderUses {
  std::set<std::string> layouts, bytes, variadics;
  std::set<std::pair<std::string, std::string>> prototypes;
};

llvm::Expected<std::string> ConvertUnit(const RuleRegistry &rules,
                                        const Source &source,
                                        clang::FileID input, Names &names);
llvm::Expected<TrustCOutputs> ConvertFiles(const RuleRegistry &rules,
                                           const Source &source,
                                           clang::FileID input, Names &names,
                                           const TrustCFiles &layout,
                                           SharedHeaderUses *shared,
                                           bool collect);
} // namespace cpp2rust::converter2
