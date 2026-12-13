// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/rules/registry.h"

#include <clang/AST/Attr.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringExtras.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>

#include "converter2/ast_helpers.h"
#include "converter2/rules/decls.h"
#include "converter2/rules/expr_matcher.h"
#include "converter2/rules/rule_keys.h"
#include "converter2/rules/rules_loader.h"
#include "converter2/rules/type_matcher.h"

namespace cpp2rust::converter2 {

RuleCatalog::RuleCatalog(std::filesystem::path index_dir,
                         std::filesystem::path target_dir)
    : index_dir_(index_dir.empty() ? RULES_INDEX_DIR : std::move(index_dir)),
      target_dir_(target_dir.empty() ? RULES_IR_DIR : std::move(target_dir)) {}

const llvm::json::Object &RuleCatalog::Read(const std::filesystem::path &path,
                                            bool required) {
  auto [it, inserted] = files_.try_emplace(path.string());
  if (inserted && (required || std::filesystem::exists(path)))
    it->second = RulesLoader::ReadIndex(path);
  return it->second;
}

const llvm::json::Object &RuleCatalog::SourceIndex(bool cxx) {
  return Read(index_dir_ / (cxx ? "cpp.json" : "c.json"), true);
}

llvm::Expected<const protocols::ContractTable *>
RuleCatalog::BoundaryContracts() {
  if (!boundary_contracts_) {
    auto loaded = protocols::ContractTable::LoadConfigured();
    if (!loaded)
      return loaded.takeError();
    boundary_contracts_ = std::move(*loaded);
  }
  return &*boundary_contracts_;
}

const llvm::json::Object *RuleCatalog::Find(const std::string &dir,
                                            const std::string &name) {
  auto module = target_dir_ / dir;
  // Native rule entries can also be used by the checked converter.
  if (auto *rule = Read(module / "ir_refcount.json", false).getObject(name))
    return rule;
  return Read(module / "ir_unsafe.json", false).getObject(name);
}

namespace {
bool pointsToUserType(clang::QualType type) {
  if (!type->isPointerType()) {
    return false;
  }
  auto tag = type->getPointeeType()->getAsTagDecl();
  return tag && IsUserDefinedDecl(tag);
}

bool isRuleName(llvm::StringRef name) {
  return name.size() > 1 && (name[0] == 'f' || name[0] == 't') &&
         llvm::all_of(name.drop_front(), llvm::isDigit);
}

// C 规则加载适配：Linux 宏别名展开后可能具有相同的源模式。
// 仅合并无参 C 整数字面量、源类型/数值及完整简单目标均相同的重复项；
// 不为目标不同的歧义选择任意规则，也不改变 Matcher 的匹配与特化次序。
bool sameCConstant(clang::ASTContext &ctx, const clang::NamedDecl *a,
                   const TranslationRule::ExprRule &target_a,
                   const clang::NamedDecl *b,
                   const TranslationRule::ExprRule &target_b) {
  if (ctx.getLangOpts().CPlusPlus)
    return false;
  auto literal = [](const clang::NamedDecl *decl) {
    auto fn = decl->getAsFunction();
    return fn && fn->param_empty() && !fn->getDescribedFunctionTemplate()
               ? llvm::dyn_cast<clang::IntegerLiteral>(
                     RuleDecls::SkipImplicit(RuleDecls::GetReturned(fn)))
               : nullptr;
  };
  auto *lhs = literal(a);
  auto *rhs = literal(b);
  if (!lhs || !rhs || !ctx.hasSameType(lhs->getType(), rhs->getType()) ||
      lhs->getValue() != rhs->getValue() ||
      !ctx.hasSameType(a->getAsFunction()->getReturnType(),
                       b->getAsFunction()->getReturnType()))
    return false;
  auto *text_a =
      target_a.body.size() == 1
          ? std::get_if<TranslationRule::TextFragment>(&target_a.body[0])
          : nullptr;
  auto *text_b =
      target_b.body.size() == 1
          ? std::get_if<TranslationRule::TextFragment>(&target_b.body[0])
          : nullptr;
  const auto &type_a = target_a.return_type;
  const auto &type_b = target_b.return_type;
  return text_a && text_b && text_a->text == text_b->text &&
         target_a.params.empty() && target_b.params.empty() &&
         !target_a.multi_statement && !target_b.multi_statement &&
         !target_a.is_extern && !target_b.is_extern &&
         target_a.include == target_b.include && type_a.type == type_b.type &&
         type_a.include == type_b.include &&
         type_a.is_refcount_pointer == type_b.is_refcount_pointer &&
         type_a.is_unsafe_pointer == type_b.is_unsafe_pointer;
}

Matcher::Bindings getBindings(const clang::NamedDecl *rule,
                              llvm::ArrayRef<clang::TemplateArgument> args) {
  Matcher::Bindings bindings;
  auto tmpl = llvm::dyn_cast<clang::TemplateDecl>(rule);
  if (!tmpl) {
    return bindings;
  }
  auto params = tmpl->getTemplateParameters();
  for (unsigned i = 0; i < params->size() && i < args.size(); ++i) {
    auto name = params->getParam(i)->getName();
    unsigned n = 0;
    if (!name.consume_front("T") || name.getAsInteger(10, n) ||
        args[i].getKind() == clang::TemplateArgument::Pack) {
      continue;
    }
    bindings.resize(std::max<size_t>(bindings.size(), n));
    bindings[n - 1] = args[i];
  }
  return bindings;
}

} // namespace

void RuleRegistry::addRule(const std::string &dir, const std::string &name,
                           const clang::NamedDecl *decl) {
  auto &ctx = context();
  auto *rule = catalog_.Find(dir, name);
  // 普通 C 内建标量无目标规则时保留原生表示；显式映射仍优先。
  auto *alias = llvm::dyn_cast<clang::TypedefNameDecl>(decl);
  if (!rule && !ctx.getLangOpts().CPlusPlus && alias &&
      alias->getUnderlyingType()->isArithmeticType())
    return;
  if (!rule) {
    auto &diagnostics = ctx.getDiagnostics();
    auto id = diagnostics.getCustomDiagID(clang::DiagnosticsEngine::Error,
                                          "missing target rule %0::%1");
    diagnostics.Report(decl->getLocation(), id) << dir << name;
    return;
  }
  if (!name.starts_with('f')) {
    auto keys = RuleKeys::GetTypeKeys(decl);
    assert(!keys.empty() && "type rule has no key");
    for (auto key : keys) {
      types_.emplace(
          key, TypeRuleDecl{decl, TranslationRule::ParseTypeRuleJSON(*rule)});
    }
    return;
  }
  auto expr_rule = TranslationRule::ParseExprRuleJSON(*rule);
  if (!expr_rule) {
    auto &diagnostics = ctx.getDiagnostics();
    auto id = diagnostics.getCustomDiagID(clang::DiagnosticsEngine::Error,
                                          "invalid target rule %0::%1: %2");
    diagnostics.Report(decl->getLocation(), id)
        << dir << name << llvm::toString(expr_rule.takeError());
    return;
  }
  assert((decl->getAsFunction() || llvm::isa<clang::VarDecl>(decl)) &&
         "expression rule is neither a function nor a variable");
  auto keys = RuleKeys::GetExprKeys(sema_, decl);
  if (keys.empty()) {
    auto &diagnostics = ctx.getDiagnostics();
    auto id = diagnostics.getCustomDiagID(clang::DiagnosticsEngine::Error,
                                          "cannot match source rule %0::%1");
    diagnostics.Report(decl->getLocation(), id) << dir << name;
    return;
  }
  for (const auto &key : keys) {
    auto [begin, end] = exprs_.equal_range(key);
    if (std::any_of(begin, end, [&](const auto &candidate) {
          return sameCConstant(ctx, decl, *expr_rule, candidate.second.decl,
                               candidate.second.rule);
        }))
      continue;
    exprs_.emplace(key, ExprRuleDecl{decl, *expr_rule});
  }
}

void RuleRegistry::addCxxRules(const clang::NamespaceDecl *rules) {
  for (auto child : rules->decls()) {
    auto ns = llvm::dyn_cast<clang::NamespaceDecl>(child);
    if (!ns) {
      continue;
    }
    auto dir = ns->getName();
    bool is_rule_dir = dir.consume_front("cpp2rust_rules_");
    if (!is_rule_dir) {
      llvm::report_fatal_error("rule namespace is not named after a rule dir");
    }
    for (auto decl : ns->decls()) {
      auto named = llvm::cast<clang::NamedDecl>(decl);
      if (!isRuleName(named->getName())) {
        llvm::report_fatal_error("declaration is not a rule");
      }
      addRule(dir.str(), named->getName().str(), named);
    }
  }
}

void RuleRegistry::addCRule(const clang::NamedDecl *decl) {
  auto identifier = decl->getName();
  if (!identifier.consume_front("cpp2rust_rules_")) {
    return;
  }
  auto [dir, name] = identifier.rsplit('_');
  if (!isRuleName(name)) {
    llvm::report_fatal_error("declaration is not a rule");
  }
  addRule(dir.str(), name.str(), decl);
}

struct RuleRegistry::ExprMatch {
  const ExprRuleDecl *rule_decl = nullptr;
  llvm::ArrayRef<clang::TemplateArgument> args;
};

RuleRegistry::ExprMatch RuleRegistry::findExpr(const clang::Expr *use) const {
  ExprMatch best;
  if (ExprHasUserDefinedDecl(use))
    return best;
  auto consider = [&](const RuleKeys::ExprKey &key) {
    auto [begin, end] = exprs_.equal_range(key);
    for (auto it = begin; it != end; ++it) {
      auto args = AstMatcher::Match(sema_, use, it->second.decl);
      if (!args) {
        continue;
      }
      if (best.rule_decl) {
        auto better = AstMatcher::MoreSpecialized(sema_, use, it->second.decl,
                                                  best.rule_decl->decl);
        if (!better) {
          use->dump(llvm::errs(), sema_.Context);
          it->second.decl->dump(llvm::errs());
          best.rule_decl->decl->dump(llvm::errs());
          llvm::report_fatal_error(
              "use matches several rules, none more specialized");
        }
        if (better != it->second.decl) {
          continue;
        }
      }
      best = {&it->second, *args};
    }
  };
  auto key = RuleKeys::GetExprKey(sema_.Context, use);
  if (!key) {
    return best;
  }
  consider(*key);
  if (auto member = std::get_if<RuleKeys::Member>(&*key)) {
    consider(RuleKeys::Unqualified{member->name});
  }
  if (std::holds_alternative<RuleKeys::Constructor>(*key)) {
    auto type = RuleDecls::SkipImplicit(use)->getType();
    if (auto record = type.getCanonicalType()->getAsCXXRecordDecl();
        record && !type->isDependentType() && !IsUserDefinedDecl(record)) {
      consider(RuleKeys::kAnyConstructor);
    }
  }
  return best;
}

struct RuleRegistry::TypeRuleMatch {
  const TypeRuleDecl *rule_decl = nullptr;
  AstMatcher::TypeMatch match;
};

RuleRegistry::TypeRuleMatch RuleRegistry::findType(clang::QualType use) const {
  TypeRuleMatch best;
  auto &ctx = sema_.Context;
  auto consider = [&](clang::QualType type, bool templates) {
    for (auto key : RuleKeys::GetTypeKeys(ctx, type)) {
      auto [begin, end] = types_.equal_range(key);
      for (auto it = begin; it != end; ++it) {
        if (!templates && llvm::isa<clang::TemplateDecl>(it->second.decl)) {
          continue;
        }
        auto match = AstMatcher::MatchType(sema_, type, it->second.decl);
        if (!match) {
          continue;
        }
        if (best.rule_decl) {
          auto better = AstMatcher::MoreSpecializedType(sema_, it->second.decl,
                                                        best.rule_decl->decl);
          if (!better) {
            type.dump(llvm::errs(), ctx);
            it->second.decl->dump(llvm::errs());
            best.rule_decl->decl->dump(llvm::errs());
            llvm::report_fatal_error(
                "type matches several rules, none more specialized");
          }
          if (better != it->second.decl) {
            continue;
          }
        }
        best = {&it->second, *std::move(match)};
      }
    }
  };
  auto skipped = RuleDecls::SkipInternalTypedefs(ctx, use);
  if (RuleDecls::SpelledTypedef(ctx, skipped) !=
      RuleDecls::SpelledTypedef(ctx, use)) {
    consider(use, /*templates=*/false);
    if (best.rule_decl) {
      return best;
    }
  }
  use = skipped;
  if (auto tag = use->getAsTagDecl();
      tag &&
      (IsUserDefinedDecl(tag) || tag->hasAttr<clang::TransparentUnionAttr>())) {
    return best;
  }
  consider(use, /*templates=*/true);
  if (!best.rule_decl) {
    auto spelled = RuleDecls::SpelledTypedef(ctx, use);
    if (spelled && !IsUserDefinedDecl(spelled)) {
      // 对应上游 31427f96：显式别名规则优先，无规则时继续匹配底层类型。
      return findType(use.getCanonicalType());
    }
  }
  return best;
}

RuleRegistry::RuleRegistry(clang::Sema &sema, RuleCatalog &catalog)
    : sema_(sema), catalog_(catalog) {
  auto &ctx = context();
  for (auto decl : ctx.getTranslationUnitDecl()->decls()) {
    auto named = llvm::dyn_cast<clang::NamedDecl>(decl);
    if (!named || !named->getIdentifier()) {
      continue;
    }
    if (!ctx.getLangOpts().CPlusPlus) {
      addCRule(named);
    } else if (auto ns = llvm::dyn_cast<clang::NamespaceDecl>(named);
               ns && ns->getName() == "cpp2rust_rules") {
      addCxxRules(ns);
    }
  }
}

Matcher::Match<const TranslationRule::ExprRule>
RuleRegistry::Search(const clang::Expr *expr) const {
  auto match = findExpr(expr);
  if (!match.rule_decl) {
    return {};
  }
  return {&match.rule_decl->rule,
          getBindings(match.rule_decl->decl, match.args)};
}

bool RuleRegistry::HasExprRule(const clang::FunctionDecl *decl) const {
  auto key = RuleKeys::GetDeclKey(decl);
  if (!key) {
    return false;
  }
  auto member = std::get_if<RuleKeys::Member>(&*key);
  return exprs_.contains(*key) ||
         (member && exprs_.contains(RuleKeys::Unqualified{member->name}));
}

Matcher::Match<const TranslationRule::TypeRule>
RuleRegistry::Search(clang::QualType qual_type) const {
  auto match = findType(qual_type);
  if (!match.rule_decl) {
    return {};
  }
  auto bindings = getBindings(match.rule_decl->decl, match.match.args);
  if (auto generic = match.rule_decl->rule.generic) {
    return Search(bindings.at(generic - 1).getAsType());
  }
  return {&match.rule_decl->rule, std::move(bindings)};
}

const TranslationRule::ExprRule *
RuleRegistry::GetExprRule(const clang::Expr *expr) const {
  auto match = findExpr(expr);
  return match.rule_decl ? &match.rule_decl->rule : nullptr;
}

bool RuleRegistry::MapsToPointer(clang::QualType qual_type) const {
  auto rule = Search(qual_type).first;
  if (!rule) {
    return pointsToUserType(qual_type);
  }
  return rule->type_info.is_pointer();
}

bool RuleRegistry::MapsToRefcountPointer(clang::QualType qual_type) const {
  auto rule = Search(qual_type).first;
  if (!rule) {
    return pointsToUserType(qual_type);
  }
  return rule->type_info.is_refcount_pointer;
}

bool RuleRegistry::IsLibcPassthrough(const clang::Expr *expr) const {
  const auto *tgt_ir = GetExprRule(expr);
  if (tgt_ir == nullptr || !tgt_ir->body.empty() || !tgt_ir->is_extern) {
    return false;
  }
  if (const auto *call = clang::dyn_cast<clang::CallExpr>(expr)) {
    expr = call->getCallee();
  }
  const auto *ref =
      clang::dyn_cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
  const auto *decl = ref != nullptr ? ref->getDecl() : nullptr;
  return decl != nullptr &&
         decl->getASTContext().getSourceManager().isInSystemHeader(
             decl->getLocation());
}

std::string RuleRegistry::MappedType(clang::QualType type) const {
  auto *rule = Search(type).first;
  return rule ? rule->type_info.type : std::string();
}

const TranslationRule::TypeRule *
RuleRegistry::GetTypeRule(clang::QualType type) const {
  if (const auto *rule = Search(type).first)
    return rule;
  return Search(type.getDesugaredType(context())).first;
}

const TranslationRule::TypeRule *
RuleRegistry::GetByteReprRule(clang::QualType type) const {
  const auto *rule = GetTypeRule(type.getUnqualifiedType());
  return rule && !rule->byte_repr.empty() ? rule : nullptr;
}

bool RuleRegistry::IsNativePointer(clang::QualType type) const {
  if (!type->isPointerType() || type->isVoidPointerType() ||
      type->isFunctionPointerType())
    return false;
  const auto *rule = GetTypeRule(type.getUnqualifiedType());
  return rule && rule->type_info.is_unsafe_pointer;
}

const TranslationRule::TypeRule *
RuleRegistry::GetNativeRecordRule(clang::QualType type) const {
  auto *record = type->getAsRecordDecl();
  if (!record || IsUserDefinedDecl(record))
    return nullptr;
  const auto *rule = GetTypeRule(type);
  if (!rule || rule->initializer.empty() || rule->owned_record)
    return nullptr;
  if (record->getIdentifier())
    return rule->native_record == record->getName() ? rule : nullptr;
  // System typedefs can have a chain of aliases, e.g. sigset_t for
  // __sigset_t. Require the actual underlying record, not just its spelling.
  auto &ctx = context();
  auto *name = &ctx.Idents.get(rule->type_info.type);
  for (const auto *decl : ctx.getTranslationUnitDecl()->lookup(name))
    if (const auto *alias = clang::dyn_cast<clang::TypedefNameDecl>(decl);
        alias && !IsUserDefinedDecl(alias) &&
        ctx.hasSameUnqualifiedType(alias->getUnderlyingType(), type))
      return rule;
  return nullptr;
}

} // namespace cpp2rust::converter2
