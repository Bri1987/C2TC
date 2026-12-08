#pragma once

#include <llvm/Support/Error.h>

#include "c2trustc_lib.h"

namespace cpp2rust::converter2 {
struct UnitAnalysis;
struct UnitPlan;
class Source;
class RuleRegistry;
class Names;
class TrustCFiles;

llvm::Expected<std::string> EmitUnit(const UnitAnalysis &unit,
                                     const UnitPlan &plan, const Source &source,
                                     const RuleRegistry &rules, Names &names);
llvm::Expected<TrustCOutputs>
EmitFiles(const UnitAnalysis &unit, const UnitPlan &plan, const Source &source,
          const RuleRegistry &rules, Names &names, const TrustCFiles &layout);
} // namespace cpp2rust::converter2
