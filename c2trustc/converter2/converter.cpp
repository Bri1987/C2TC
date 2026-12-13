#include "converter2/converter.h"

#include "converter2/analysis.h"
#include "converter2/emit.h"
#include "converter2/plan.h"
#include "converter2/rules/registry.h"
#include "converter2/support.h"

namespace cpp2rust::converter2 {
namespace {
template <class Result, class Emit>
llvm::Expected<Result> Convert(const RuleRegistry &rules, const Source &source,
                               clang::FileID input, Names &names, Emit emit,
                               SharedHeaderUses *shared = nullptr) {
  if (&rules.context() != &names.context())
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "[C2TC-INTERNAL] conversion requires a single AST context");
  auto unit = Analysis(rules).AnalyzeUnit(input);
  if (!unit)
    return unit.takeError();
  auto plan = BuildUnitPlan(*unit, source, rules.context(), shared);
  if (!plan)
    return plan.takeError();
  return emit(*unit, *plan);
}
} // namespace

llvm::Expected<std::string> ConvertUnit(const RuleRegistry &rules,
                                        const Source &source,
                                        clang::FileID input, Names &names) {
  return Convert<std::string>(
      rules, source, input, names, [&](auto &unit, auto &plan) {
        return EmitUnit(unit, plan, source, rules, names);
      });
}

llvm::Expected<TrustCOutputs> ConvertFiles(const RuleRegistry &rules,
                                           const Source &source,
                                           clang::FileID input, Names &names,
                                           const TrustCFiles &layout,
                                           SharedHeaderUses *shared,
                                           bool collect) {
  return Convert<TrustCOutputs>(
      rules, source, input, names,
      [&](auto &unit, auto &plan) -> llvm::Expected<TrustCOutputs> {
        if (collect)
          return TrustCOutputs{};
        return EmitFiles(unit, plan, source, rules, names, layout);
      },
      shared);
}
} // namespace cpp2rust::converter2
