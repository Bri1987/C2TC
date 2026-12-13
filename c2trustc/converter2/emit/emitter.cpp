#include "converter2/emit/emitter.h"

#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecordLayout.h>
#include <llvm/Support/FormatVariadic.h>

#include <algorithm>
#include <utility>

#include "converter2/ast_helpers.h"
#include "converter2/emit.h"
#include "converter2/rules/registry.h"
#include "generator/state_machine.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2::emit {
Emitter::Emitter(const Source &source, const RuleRegistry &rules, Names &names,
                 const UnitAnalysis &unit, const UnitPlan &plan)
    : source_(source), rules_(rules), names_(names), printer_(names),
      types_(unit.types), native_format_types_(unit.native_format_types),
      hoisted_(plan.hoisted), byte_records_(plan.byte_records),
      cached_global_uses_(plan.cached_global_uses) {}

llvm::Expected<std::string> Emitter::Run(clang::FileID input,
                                         llvm::ArrayRef<Rewrite> roots) {
  auto edits = RenderEdits(roots);
  if (!edits)
    return edits.takeError();
  auto body = source_.Apply(input, *edits);
  if (!body)
    return body.takeError();
  return support_.RenderPreamble() + *body;
}

llvm::Expected<std::string>
Emitter::RunFile(const std::filesystem::path &path,
                 llvm::ArrayRef<FilePart> parts, clang::FileID input,
                 llvm::ArrayRef<Rewrite> roots,
                 std::set<std::string> &shared_support, bool included,
                 PrivatePointerReprs *private_reprs) {
  support_.UseSharedDefinitions(shared_support, included);
  output_path_ = path;
  private_reprs_ = private_reprs;
  const auto &sm = names_.context().getSourceManager();
  auto begin = sm.getLocForStartOfFile(input);
  std::string body;
  for (const auto &part : parts) {
    if (auto *include = std::get_if<std::filesystem::path>(&part)) {
      body += "\n#include \"" + include->generic_string() + "\"\n";
      continue;
    }
    auto range = std::get<clang::tooling::Range>(part);
    auto first = range.getOffset(), last = first + range.getLength();
    auto at = [&](unsigned position) {
      // A retained system macro can start a declaration. Compare its
      // location in this file, not the offset inside the macro expansion.
      return std::lower_bound(roots.begin(), roots.end(), position,
                              [&](const Rewrite &root, unsigned p) {
                                auto loc = sm.getFileLoc(root.range.getBegin());
                                return sm.getFileOffset(loc) < p;
                              });
    };
    auto edits = RenderEdits({at(first), at(last)});
    if (!edits)
      return edits.takeError();
    auto segment = source_.Compose(
        clang::CharSourceRange::getCharRange(begin.getLocWithOffset(first),
                                             begin.getLocWithOffset(last)),
        *edits);
    if (!segment)
      return segment.takeError();
    body += *segment;
  }
  return (path.extension() == ".th" ? "#pragma once\n" : "") +
         support_.RenderPreamble() + body;
}

llvm::Expected<std::vector<SourceEdit>>
Emitter::RenderEdits(llvm::ArrayRef<Rewrite> roots) {
  std::vector<SourceEdit> edits;
  for (const auto &root : roots) {
    auto text = Render(root);
    if (!text)
      return text.takeError();
    text->insert(0, std::exchange(embedded_records_, {}) +
                        std::exchange(pending_pointer_casts_, {}));
    edits.push_back({root.range, std::move(*text)});
  }
  for (size_t i = 0; i < roots.size(); ++i) {
    if (auto *signature = std::get_if<Signature>(&roots[i].change)) {
      auto found = local_declarations_.find(signature->decl);
      if (found != local_declarations_.end())
        edits[i].text.insert(0, found->second);
    }
  }
  return edits;
}

llvm::Expected<std::string> Emitter::Render(const Rewrite &rewrite) {
  if (const auto *signature = std::get_if<Signature>(&rewrite.change);
      signature && signature->decl->doesThisDeclarationHaveABody())
    next_return_ = 0;
  std::vector<SourceEdit> children;
  for (const auto &child : rewrite.children) {
    auto text = Render(child);
    if (!text)
      return text.takeError();
    children.push_back({child.range, std::move(*text)});
  }
  auto text = std::visit(
      [&](const auto &op) { return Render(op, rewrite.range, children); },
      rewrite.change);
  const auto *access = std::get_if<AccessInfo>(&rewrite.change);
  if (!text || !access)
    return text;
  switch (access->kind) {
  case AccessKind::Read:
  case AccessKind::IsNull:
  case AccessKind::Write:
  case AccessKind::ReadWrite:
  case AccessKind::Borrow:
    break;
  default:
    return text;
  }
  // Track the semantic access here, before formatting can split its rewrite
  // into separate setup, check and cleanup lines.
  switch (access->path) {
  case AccessPath::CheckedPointer:
  case AccessPath::IndirectPointerRead:
  case AccessPath::FixedArrayElement:
  case AccessPath::ManagedObject:
  case AccessPath::StaticObject:
  case AccessPath::TemporaryObject:
    return source_.WithOriginalLine(access->place->getExprLoc(),
                                    std::move(*text));
  default:
    return text;
  }
}

llvm::Expected<std::string>
Emitter::Operand(const clang::Expr *expr,
                 llvm::ArrayRef<SourceEdit> edits) const {
  // A lowered address is a primary expression. TrustC can parse parentheses
  // around a leading Ptr<T>:: constructor as a cast.
  if (const auto *address =
          clang::dyn_cast<clang::UnaryOperator>(expr->IgnoreParenCasts());
      address && address->getOpcode() == clang::UO_AddrOf)
    expr = expr->IgnoreParens();
  auto operand = Compose(
      clang::CharSourceRange::getTokenRange(expr->getSourceRange()), edits);
  if (!operand)
    return operand.takeError();
  if (const auto *binary =
          clang::dyn_cast<clang::BinaryOperator>(expr->IgnoreImpCasts());
      binary && binary->getOpcode() == clang::BO_Comma)
    *operand = "(" + *operand + ")";
  return operand;
}

llvm::Expected<std::string>
Emitter::Compose(clang::CharSourceRange range,
                 llvm::ArrayRef<SourceEdit> edits) const {
  auto parent = source_.Locate(range);
  if (!parent)
    return parent.takeError();
  std::vector<SourceEdit> inside;
  for (const auto &edit : edits) {
    auto child = source_.Locate(edit.range);
    if (!child)
      return child.takeError();
    if (child->file == parent->file &&
        child->bytes.getOffset() >= parent->bytes.getOffset() &&
        child->bytes.getOffset() + child->bytes.getLength() <=
            parent->bytes.getOffset() + parent->bytes.getLength())
      inside.push_back(edit);
  }
  return source_.Compose(range, inside);
}

llvm::Expected<std::string>
Emitter::Render(const std::vector<Signature> &signatures,
                clang::CharSourceRange range, llvm::ArrayRef<SourceEdit>) {
  std::string text;
  for (const auto &signature : signatures) {
    auto prototype = Render(signature, range, {});
    if (!prototype)
      return prototype.takeError();
    // TrustC attributes move flags after a block-scope prototype to the
    // declared function. Emit its declaration before the enclosing body.
    auto *owner = clang::dyn_cast<clang::FunctionDecl>(
        signature.decl->getLexicalDeclContext());
    (owner ? local_declarations_[owner] : text) += *prototype + ";\n";
  }
  return text;
}

llvm::Expected<std::string> Emitter::Render(Signature signature,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  // Prepare shared callbacks before the function, alongside its other
  // support definitions. Body edits may cover only a single expression.
  if (signature.body)
    for (const auto &conversion : signature.body->expressions.pointer_values)
      PointerValueConversion(conversion.from, conversion.to);
  auto text = signature.rebuild_declarator
                  ? llvm::Expected<std::string>(FunctionDeclarator(signature))
                  : source_.Compose(range, edits);
  if (!text)
    return text.takeError();
  text->insert(0, signature.native_boundary ? "_Unsafe " : "_Safe ");
  if (signature.native_boundary)
    return text;
  auto *decl = signature.decl;
  const bool argv_entry = HasArgvEntry(*decl);
  if (argv_entry)
    text->insert(0, "static ");
  if (!argv_entry && decl->hasExternalFormalLinkage() &&
      !decl->getPreviousDecl() &&
      names_.GetName(decl->getCanonicalDecl()) != decl->getName()) {
    auto alias =
        llvm::formatv(" __asm__(\"{0}\")", decl->getName().str()).str();
    if (decl->doesThisDeclarationHaveABody())
      *text = *text + alias + ";\n" + *text;
    else
      *text += alias;
  }
  std::string prefix;
  // Keep the argv owner alive throughout the converted main call.
  if (argv_entry && decl->doesThisDeclarationHaveABody()) {
    support_.RequireHeader("entry.th");
    prefix =
        "static _Safe int __c2tc_main(int, Ptr<Ptr<char>>);\n"
        "_Safe int main(int argc, char **argv) {\n"
        "    C2TCArgv __c2tc_args = C2TCArgv::from_native(argv);\n"
        "    int __c2tc_status = __c2tc_main(argc, __c2tc_args.as_ptr());\n"
        "    return __c2tc_status;\n}\n";
  }
  if (signature.body) {
    auto wrappers =
        BoundaryDefinitions(signature.body->expressions.boundary_uses);
    if (!wrappers)
      return wrappers.takeError();
    prefix += *wrappers;
    // The bound is spelled in the parameter list, but evaluated on entry.
    for (auto *param : decl->parameters()) {
      if (!param->getType()->isPointerType() ||
          !param->getType()->getPointeeType()->isVariableArrayType())
        continue;
      auto width = BindRowWidth(param, edits);
      if (!width)
        return width.takeError();
      row_bounds_[param] = std::move(*width);
    }
    for (const auto &access : signature.body->expressions.accesses) {
      const auto kind = access.ClassifyFieldAccess(types_);
      if (kind == FieldAccessKind::None)
        continue;
      auto helper = FieldHelper(access);
      if (field_helpers_.insert(helper).second) {
        support_.RequireHeader("rc.th");
        support_.RequireHeader("libc2tc_macros.th");
        prefix += support_.DefineOnce(
            helper,
            llvm::formatv(
                "C2TC_DEFINE_FIELD_PLACE{0}({1}, ({2}), ({3}), {4})\n",
                access.place->getType()->isFunctionPointerType() ? "_FNPTR" : "",
                helper, GetUnboxedTypeAsString(access.record),
                GetUnboxedTypeAsString(access.place->getType()),
                FieldPath(access))
                .str());
      }
      if (kind == FieldAccessKind::Write &&
          field_helpers_.insert(helper + "_write").second)
        prefix += FieldWriter(access, helper);
    }
    for (auto *global : signature.body->forward_globals) {
      support_.RequireHeader("static_storage.th");
      prefix += EmitGlobalGetterDecl(global,
                                     GetUnboxedTypeAsString(global->getType()));
    }
    for (const auto &local : signature.body->static_locals) {
      auto type =
          GetUnboxedTypeAsString(local.decl->getType().getCanonicalType());
      prefix += llvm::formatv(
                    "static _Thread_local {0}{1} {2} = (({3})0x{4:x-}ULL);\n",
                    local.decl->getType().isConstQualified() ? "const " : "",
                    type, names_.GetName(local.decl), type, local.bits)
                    .str();
    }
  }
  return prefix + *text;
}

std::string Emitter::GlobalGetter(std::string_view name) {
  return names_.Helper(std::string(name) + "_get",
                       "global:" + std::string(name));
}

std::string Emitter::GlobalCache(const clang::VarDecl *decl) {
  return names_.Helper(names_.GetName(decl) + "_cache",
                       "cache:" + names_.GetID(decl->getCanonicalDecl()));
}

std::string Emitter::RowWidth(const clang::VarDecl *decl) {
  return names_.Helper(names_.GetName(decl) + "_width",
                       "row-width:" + names_.GetID(decl));
}

llvm::Expected<std::string>
Emitter::BindRowWidth(const clang::VarDecl *decl,
                      llvm::ArrayRef<SourceEdit> edits) {
  auto *row = names_.context().getAsVariableArrayType(
      decl->getType()->getPointeeType());
  auto bound = Operand(row->getSizeExpr(), edits);
  if (!bound)
    return bound.takeError();
  return llvm::formatv("size_t {0} = c2tc_array_bound<{1}, {2}>({3});\n",
                       RowWidth(decl), GetUnboxedTypeAsString(row->getElementType()),
                       GetUnboxedTypeAsString(row->getSizeExpr()->getType()), *bound)
      .str();
}

std::string Emitter::StaticKey(const clang::VarDecl *decl) {
  return names_.Helper(names_.GetName(decl) + "_key",
                       "static-key:" + names_.GetID(decl->getCanonicalDecl()));
}

llvm::Expected<std::string> Emitter::Render(SwitchContinue path,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  if (path == SwitchContinue::Request)
    return std::string("{ __c2tc_switch_continue = 1; break; }");
  auto body = Compose(range, edits);
  if (!body)
    return body.takeError();
  auto exit = path == SwitchContinue::Resume
                  ? "{ __c2tc_switch_continue = 0; continue; }"
                  : "break;";
  return llvm::formatv("{{ {0}\nif (__c2tc_switch_continue) {1}\n}", *body,
                       exit)
      .str();
}

llvm::Expected<std::string> Emitter::Render(EmptyStatement statement,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  return std::string(statement == EmptyStatement::Block ? "{}" : ";");
}

llvm::Expected<std::string> Emitter::Render(ReturnTail tail,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  if (tail == ReturnTail::Zero)
    return std::string("return 0;\n}");
  support_.RequireHeader("rc.th");
  return std::string("c2tc_missing_return();\n}");
}

llvm::Expected<std::string> Emitter::Render(const JumpRegion &region,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto names = macros::StateMachineNames::Fresh(region.id);
  if (!region.exits_with_break && !region.exits_with_continue)
    names.control.clear();
  macros::StateMachine machine{
      std::move(names),
      {},
      "__c2tc_jump",
      region.exits_with_break && !region.selection ? "break" : "",
      region.exits_with_continue ? "continue" : ""};
  std::vector<macros::DispatchCase> cases;
  std::optional<size_t> fallback;
  for (const auto &arm : region.arms) {
    auto text = Compose(arm.body, edits);
    if (!text)
      return text.takeError();
    for (auto *branch : arm.cases) {
      if (auto *value = clang::dyn_cast<clang::CaseStmt>(branch)) {
        auto predicate =
            [&](const clang::Expr *bound,
                std::string_view op) -> llvm::Expected<std::string> {
          auto operand = Operand(bound, edits);
          if (!operand)
            return operand.takeError();
          return llvm::formatv(
                     "__c2tc_selector {0} ((__typeof__(__c2tc_selector))({1}))",
                     op, *operand)
              .str();
        };
        auto condition =
            predicate(value->getLHS(), value->getRHS() ? ">=" : "==");
        if (!condition)
          return condition.takeError();
        if (value->getRHS()) {
          auto upper = predicate(value->getRHS(), "<=");
          if (!upper)
            return upper.takeError();
          *condition += " && " + *upper;
        }
        cases.push_back({std::move(*condition), machine.arms.size()});
      } else {
        fallback = machine.arms.size();
      }
    }
    std::string entry;
    for (const auto &jump : arm.entries)
      entry += llvm::formatv("if (__c2tc_nested_jump == {0}) {{ "
                             "__c2tc_nested_jump = 0; goto {1}; }\n",
                             jump.id, names_.GetName(jump.target))
                   .str();
    machine.arms.push_back({arm.labels, entry + *text});
  }
  std::string text = "{\n";
  if (region.selection) {
    auto *expr = region.selection->getCond();
    auto selector = Operand(expr, edits);
    if (!selector)
      return selector.takeError();
    text += llvm::formatv("{0} __c2tc_selector = {1};\n",
                          GetUnboxedTypeAsString(expr->getType()), *selector)
                .str();
    if (fallback)
      cases.push_back({{}, *fallback});
  }
  auto hoisted = EmitHoistedDecls(region.hoisted);
  if (!hoisted)
    return hoisted.takeError();
  text += *hoisted;
  text += region.selection ? macros::EmitSwitch(machine, cases)
                           : macros::EmitGotoBlock(machine);
  return text + "}\n";
}

std::string Emitter::CaseLabel(unsigned selection, unsigned branch) {
  return llvm::formatv("__c2tc_case_{0}_{1}", selection, branch).str();
}

std::string Emitter::CaseScopeLabel(unsigned scope) {
  return llvm::formatv("__c2tc_case_scope_{0}", scope).str();
}

std::string Emitter::CaseResumeName(unsigned selection) {
  return llvm::formatv("__c2tc_case_resume_{0}", selection).str();
}

llvm::Expected<std::string> Emitter::Render(NestedCaseLabel label,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  auto text = CaseLabel(label.selection, label.branch) + ":";
  if (label.reset_resume)
    text += CaseResumeName(label.selection) + " = 0;";
  return text;
}

llvm::Expected<std::string> Emitter::Render(NestedCaseSwitch dispatch,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  const auto *selection = dispatch.selection;
  const auto *condition = selection->getCond();
  auto selector = Operand(condition, edits);
  if (!selector)
    return selector.takeError();
  auto body = Compose(clang::CharSourceRange::getTokenRange(
                          selection->getBody()->getSourceRange()),
                      edits);
  if (!body)
    return body.takeError();
  auto name = GetUnboxedTypeAsString(condition->getType());
  auto exit = llvm::formatv("__c2tc_case_exit_{0}", dispatch.id).str();
  std::string text =
      llvm::formatv("{{\n{0} __c2tc_case_selector = {1};\n", name, *selector)
          .str();
  const auto resume = CaseResumeName(dispatch.id);
  if (std::ranges::any_of(dispatch.entries,
                          [](const auto &entry) { return entry.has_value(); }))
    text += "unsigned int " + resume + " = 0;\n";
  text += "switch (__c2tc_case_selector) {\n";
  auto bound = [&](const clang::Expr *expr) -> llvm::Expected<std::string> {
    clang::Expr::EvalResult evaluated;
    if (!expr->EvaluateAsInt(evaluated, names_.context()))
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "[C2TC-INTERNAL] cannot evaluate a switch case");
    llvm::SmallString<32> digits;
    const auto &integer = evaluated.Val.getInt();
    integer.toString(digits);
    return llvm::formatv("(({0}){1}{2})", name, digits.str().str(),
                         integer.isUnsigned() ? "ULL" : "LL")
        .str();
  };
  bool default_case = false;
  unsigned index = 0;
  for (const auto *branch = selection->getSwitchCaseList(); branch;
       branch = branch->getNextSwitchCase(), ++index) {
    if (auto *branch_case = clang::dyn_cast<clang::CaseStmt>(branch)) {
      auto lower = bound(branch_case->getLHS());
      if (!lower)
        return lower.takeError();
      text += "case " + *lower;
      if (branch_case->getRHS()) {
        auto upper = bound(branch_case->getRHS());
        if (!upper)
          return upper.takeError();
        text += " ... " + *upper;
      }
    } else {
      default_case = true;
      text += "default";
    }
    if (auto entry = dispatch.entries[index])
      text += llvm::formatv(": {0} = {1}; goto {2};\n", resume, index + 1,
                            CaseScopeLabel(*entry))
                  .str();
    else
      text += ": goto " + CaseLabel(dispatch.id, index) + ";\n";
  }
  if (!default_case)
    text += "default: goto " + exit + ";\n";
  text += "}\ndo {\n" + *body + "\n} while (0);\n";
  if (!default_case)
    text += exit + ":;\n";
  return text + "}\n";
}

llvm::Expected<std::string> Emitter::Render(RoutedGoto jump,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  std::string result = "{ ";
  for (const auto *object : jump.drops)
    result += "c2tc_discard(" + names_.GetName(object->decl) + "); ";
  if (jump.entry)
    result += llvm::formatv("{0} = {1}; goto {2};", CaseResumeName(jump.resume),
                            jump.branch + 1, CaseScopeLabel(*jump.entry))
                  .str();
  else
    result += "goto " + names_.GetName(jump.target) + ";";
  return result + " }";
}

llvm::Expected<std::string> Emitter::Render(JumpTo jump, clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  std::string entry;
  if (jump.nested)
    entry = llvm::formatv("__c2tc_nested_jump = {0}; ", jump.label).str();
  return "{ " + entry + macros::EmitGoto("__c2tc_jump", jump.label) + "; }";
}

llvm::Expected<std::string> Emitter::Render(JumpExit exit,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  return llvm::formatv("{{ {0} = {1}; break; }",
                       macros::StateMachineNames::Fresh(exit.region).control,
                       exit.is_break ? 1 : 2)
      .str();
}

llvm::Expected<std::string> Emitter::Render(JumpPropagation change,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto original = source_.Compose(range, edits);
  if (!original)
    return original.takeError();
  std::string condition;
  if (change.jump)
    condition = "__c2tc_jump != 0";
  if (change.control) {
    if (!condition.empty())
      condition += " || ";
    condition +=
        macros::StateMachineNames::Fresh(*change.control).control + " != 0";
  }
  return "{ " + *original + "\nif (" + condition + ") { break; } }";
}

std::string Emitter::StaticAddress(std::string_view owner) {
  support_.RequireHeader("static_storage.th");
  return llvm::formatv("c2tc_ptr_from_value_owned({0})", owner).str();
}

std::string Emitter::StaticOwner(const clang::Expr *place) {
  const auto *ref =
      clang::cast<clang::DeclRefExpr>(place->IgnoreParenImpCasts());
  const auto *decl = clang::cast<clang::VarDecl>(ref->getDecl());
  auto name = names_.GetName(decl->getCanonicalDecl());
  if (decl->isStaticLocal()) {
    support_.RequireHeader("static_storage.th");
    return llvm::formatv("c2tc_static_get<{0}>(&_Const {1})",
                         GetUnboxedTypeAsString(decl->getType()),
                         StaticKey(decl))
        .str();
  }
  if (cached_global_uses_.contains(ref))
    return llvm::formatv("c2tc_cached_global(&_Mut {0}, {1})",
                         GlobalCache(decl), GlobalGetter(name))
        .str();
  return GlobalGetter(name) + "()";
}

// 原生局部变量可以沿用源声明中省略的初始化。
llvm::Expected<std::string> Emitter::ConvertVarDeclInitializer(
    const clang::VarDecl *decl, const std::string &type,
    llvm::ArrayRef<SourceEdit> edits, bool native_array) {
  if (decl->getType()->isArrayType() && !native_array &&
      !IsVaCursorType(names_.context(), decl->getType()))
    return EmitFixedArrayInitializer(decl->getType(), decl->getInit(), edits);
  if (const auto *init = decl->getInit()) {
    auto value = Operand(init, edits);
    if (!value)
      return value.takeError();
    if (decl->getType()->isRecordType() && !decl->getType()->isUnionType() &&
        clang::isa<clang::InitListExpr>(init))
      return "((" + type + ")" + *value + ")";
    return value;
  }
  auto source_type = decl->getType();
  if (source_type->isPointerType() ||
      IsVaCursorType(names_.context(), source_type) || OwnedRecord(source_type))
    return GetDefaultAsString(source_type, type);
  return std::string();
}

llvm::Expected<std::string>
Emitter::NativeArrayInitializer(clang::QualType type, const clang::Expr *init,
                                llvm::ArrayRef<SourceEdit> edits) {
  if (!init || clang::isa<clang::ImplicitValueInitExpr>(init))
    return std::string("{}");
  if (const auto *literal = clang::dyn_cast<clang::StringLiteral>(init)) {
    std::string text;
    llvm::raw_string_ostream out(text);
    literal->outputString(out);
    return text;
  }
  const auto *list = clang::dyn_cast<clang::InitListExpr>(init);
  if (!list)
    return Operand(init, edits);
  auto element = names_.context().getAsArrayType(type)->getElementType();
  std::string result = "{";
  for (const auto *value : list->inits()) {
    auto item = element->isArrayType()
                    ? NativeArrayInitializer(element, value, edits)
                    : ConvertFieldInit(element, value, edits);
    if (!item)
      return item.takeError();
    result += *item + ",";
  }
  return result + "}";
}

llvm::Expected<std::string>
Emitter::EmitFixedArrayInitializer(clang::QualType type,
                                   const clang::Expr *init,
                                   llvm::ArrayRef<SourceEdit> edits) {
  support_.RequireHeader("rc.th");
  auto &ctx = names_.context();
  if (const auto *array = ctx.getAsVariableArrayType(type)) {
    const auto *size = array->getSizeExpr();
    auto bound = Operand(size, edits);
    if (!bound)
      return bound.takeError();
    const auto element = ArrayElementType(type);
    const auto index = GetUnboxedTypeAsString(size->getType());
    const auto item = array->getElementType();
    if (item->isPointerType() && !item->isFunctionPointerType() &&
        !rules_.IsNativePointer(item))
      return llvm::formatv(
                 "FixedArray<{0}>::filled(c2tc_array_bound<{0}, {1}>({2}), {3})",
                 element, index, *bound, GetDefaultAsString(item, element))
          .str();
    return llvm::formatv("c2tc_variable_array<{0}, {1}>({2})", element, index,
                         *bound)
        .str();
  }
  const auto *array = ctx.getAsConstantArrayType(type);
  const auto size = array->getSize().getLimitedValue();
  const auto element_type = array->getElementType();
  auto element = GetUnboxedTypeAsString(element_type);
  if (clang::isa_and_nonnull<clang::ImplicitValueInitExpr>(init))
    init = nullptr;
  if (!size || OwnsValue(element_type) ||
      RequiresBorrowedFunctionCopy(element_type))
    return BuildFixedArray(element_type, element, size, init, edits);
  std::string values = "{" + GetDefaultAsString(element_type, element) + "}";
  if (init) {
    auto source = Operand(init, edits);
    if (!source)
      return source.takeError();
    values =
        source->starts_with('{') ? std::move(*source) : "{" + *source + "}";
  }
  return llvm::formatv("c2tc_fixed_array(&_Const ({0}[{1}]){2})", element, size,
                       values)
      .str();
}

// 从 EmitFixedArrayInitializer 拆出的逐元素构造与补齐部分。
llvm::Expected<std::string> Emitter::BuildFixedArray(
    clang::QualType element_type, const std::string &element, uint64_t length,
    const clang::Expr *init, llvm::ArrayRef<SourceEdit> edits) {
  auto item = [&](const clang::Expr *value) {
    return ConvertFieldInit(element_type, value, edits);
  };
  if (length && !init && element_type->isArrayType()) {
    auto row = item(nullptr);
    if (!row)
      return row.takeError();
    return llvm::formatv("c2tc_fixed_array_fill<{0}, {1}>({2})", element,
                         length, *row)
        .str();
  }
  support_.RequireHeader("libc2tc_macros.th");
  const auto *list = clang::dyn_cast_or_null<clang::InitListExpr>(init);
  auto text =
      llvm::formatv("C2TC_FIXED_ARRAY_BUILD(({0}), with_capacity({1}), ",
                    element, length)
          .str();
  auto push = RequiresBorrowedFunctionCopy(element_type)
                  ? "C2TC_FIXED_ARRAY_PUSH_FNPTR((" + element + "), "
                  : "C2TC_FIXED_ARRAY_PUSH(";
  auto count = list ? list->getNumInits() : 0;
  for (unsigned i = 0; i < count; ++i) {
    auto value = item(list->getInit(i));
    if (!value)
      return value.takeError();
    text += llvm::formatv("{0}{1}); ", push, *value).str();
  }
  if (count < length) {
    auto value = item(nullptr);
    if (!value)
      return value.takeError();
    text += llvm::formatv(
                "for (size_t __c2tc_i = {0}; __c2tc_i < {1}; ++__c2tc_i) {{ "
                "{2}{3}); } ",
                count, length, push, *value)
                .str();
  }
  return text + ")";
}

std::string Emitter::GlobalVisibility(const clang::VarDecl &decl) {
  const auto *attr = decl.getAttr<clang::VisibilityAttr>();
  if (!attr || attr->isImplicit())
    return {};
  std::string text;
  llvm::raw_string_ostream out(text);
  attr->printPretty(out, names_.context().getPrintingPolicy());
  out << ' ';
  return text;
}

std::string Emitter::EmitGlobalGetterDecl(const clang::VarDecl *decl,
                                          const std::string &type) {
  return llvm::formatv("{0}_Safe Value<{1}> {2}(void);\n",
                       GlobalVisibility(*decl), type,
                       GlobalGetter(names_.GetName(decl->getCanonicalDecl())))
      .str();
}

// 地址递归依赖时，先发布根，再在同一个根里完成初始化。
std::string Emitter::DefineStaticOwner(std::string_view name,
                                       clang::QualType source,
                                       std::string_view first,
                                       std::string_view finish, bool internal) {
  support_.RequireHeader("static_storage.th");
  auto type = GetUnboxedTypeAsString(source);
  return llvm::formatv(
             "{0}_Safe Value<{1}> {2}(void) {{\n"
             "static const struct C2TCStaticKey __c2tc_key = {{0};\n"
             "if (c2tc_static_begin(&_Const __c2tc_key)) {{\n"
             "c2tc_static_store(&_Const __c2tc_key, {3});\n"
             "c2tc_static_initialize(&_Const __c2tc_key, {4});\n"
             "}\nreturn c2tc_static_get<{1}>(&_Const __c2tc_key);\n}\n",
             internal ? "static " : "", type, GlobalGetter(name), first, finish)
      .str();
}

std::string Emitter::DefineStatic(std::string_view name, clang::QualType source,
                                  std::string_view initial, bool internal) {
  auto type = GetUnboxedTypeAsString(source);
  support_.RequireHeader("libc2tc_macros.th");
  support_.RequireHeader("static_storage.th");
  return llvm::formatv("{0}C2TC_DEFINE_GLOBAL_VALUE_NAMED({1}, ({2}), {3});\n",
                       internal ? "static " : "", GlobalGetter(name), type,
                       initial)
      .str();
}

void Emitter::AlignArrayInitializer(const clang::VarDecl &decl,
                                    std::string &initial) {
  if (!decl.hasAttr<clang::AlignedAttr>())
    return;
  auto alignment = ManagedArrayAlignment(decl);
  if (!alignment || alignment->isZero())
    return;
  support_.RequireHeader("rc.th");
  initial = llvm::formatv("c2tc_align_array({0}, {1})", initial,
                          alignment->getQuantity())
                .str();
}

// 同一条源声明中的多个对象一起替换。
llvm::Expected<std::string> Emitter::Render(const GlobalDeclarations &group,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  support_.RequireHeader("static_storage.th");
  std::string text;
  const auto *first = group.declarations.front().decl;
  auto element = names_.context().getBaseElementType(first->getType());
  if (const auto *enumeration = element->getAs<clang::EnumType>()) {
    const auto *definition = enumeration->getDecl()->getDefinition();
    if (definition &&
        definition->getBeginLoc() == first->getTypeSpecStartLoc()) {
      auto spelling = Compose(
          clang::CharSourceRange::getTokenRange(definition->getSourceRange()),
          edits);
      if (!spelling)
        return spelling.takeError();
      text += *spelling + ";\n";
    }
  }
  for (const auto &[decl, definition] : group.declarations) {
    if (definition) {
      auto wrappers =
          BoundaryDefinitions(definition->initializer.boundary_uses);
      if (!wrappers)
        return wrappers.takeError();
      text += *wrappers;
    }
    auto type = GetUnboxedTypeAsString(decl->getType());
    auto name = names_.GetName(decl->getCanonicalDecl());
    const bool internal = llvm_compat::HasInternalLinkage(*decl);
    // Only a validated, non-escaping signal flag reaches this path.
    if (decl->getType().isVolatileQualified()) {
      auto initial = ConvertVarDeclInitializer(decl, "sig_atomic_t", edits);
      if (!initial)
        return initial.takeError();
      text += "static volatile _Atomic sig_atomic_t " + name;
      if (!initial->empty())
        text += " = " + *initial;
      text += ";\n";
      continue;
    }
    if (!definition || (!definition->publish_initial &&
                        !definition->initializer.static_literals.empty())) {
      if (internal)
        text += "static ";
      text += EmitGlobalGetterDecl(decl, type);
      if (!definition)
        continue;
    }
    for (auto *literal : definition->initializer.static_literals) {
      auto payload = literal->getType().getCanonicalType();
      auto initial = static_literal_values_.find(literal);
      if (initial == static_literal_values_.end())
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "[C2TC-INTERNAL] missing static compound initializer");
      text +=
          DefineStatic(LiteralName(literal), payload, initial->second, true);
    }
    auto initial = ConvertVarDeclInitializer(decl, type, edits);
    if (!initial)
      return initial.takeError();
    auto zero = GetDefaultAsString(decl->getType(), type);
    if (initial->empty())
      *initial = zero;
    AlignArrayInitializer(*decl, *initial);
    if (definition->publish_initial &&
        !RequiresBorrowedFunctionCopy(decl->getType())) {
      text += GlobalVisibility(*decl) +
              DefineStatic(name, decl->getType(), *initial, internal);
    } else {
      if (decl->getType()->isArrayType()) {
        auto value = EmitFixedArrayInitializer(decl->getType(), nullptr, {});
        if (!value)
          return value.takeError();
        zero = std::move(*value);
      }
      text += GlobalVisibility(*decl) +
              DefineStaticOwner(
                  name, decl->getType(), BoxValue(decl->getType(), type, zero),
                  BoxValue(decl->getType(), type, *initial), internal);
    }
  }
  return text;
}

llvm::Expected<std::string> Emitter::Render(const ObjectDeclarations &group,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  std::string text;
  for (const auto *object : group.objects) {
    if (object->storage == ObjectStorage::ThreadLocal)
      continue;
    auto *decl = object->decl;
    auto type = GetUnboxedTypeAsString(
        object->native_array ? names_.context()
                                   .getAsConstantArrayType(decl->getType())
                                   ->getElementType()
                             : decl->getType());
    if (object->storage == ObjectStorage::Static && decl->hasExternalStorage())
      continue;
    auto name = Name(decl);
    if (decl->getType()->isPointerType() &&
        decl->getType()->getPointeeType()->isVariableArrayType()) {
      auto width = BindRowWidth(decl, edits);
      if (!width)
        return width.takeError();
      text += *width;
    }
    if (group.initialize_only) {
      if (decl->getInit()) {
        auto value =
            ConvertVarDeclInitializer(decl, type, edits, object->native_array);
        if (!value)
          return value.takeError();
        if (object->storage == ObjectStorage::Managed)
          text += WriteValue(type, name, *value) + "; ";
        else if (object->native_array) {
          support_.RequireHeader("rc.th");
          text += "{ " +
                  ObjectDefinition(*object, type, *value, "__c2tc_array_init") +
                  " c2tc_array_assign(&_Mut " + name +
                  ", &_Const __c2tc_array_init); } ";
        } else if (decl->getType()->isArrayType()) {
          support_.RequireHeader("rc.th");
          text +=
              llvm::formatv("{{ {0} __c2tc_array_init = {1}; "
                            "safe_swap(&_Mut {2}, &_Mut __c2tc_array_init); } ",
                            type, *value, name)
                  .str();
        } else
          text += llvm::formatv("{0} = {1}; ", name, *value).str();
      }
      continue;
    }
    auto initial =
        ConvertVarDeclInitializer(decl, type, edits, object->native_array);
    if (!initial)
      return initial.takeError();
    if (object->storage == ObjectStorage::Static) {
      support_.RequireHeader("static_storage.th");
      auto key = StaticKey(decl);
      if (initial->empty())
        *initial = GetDefaultAsString(decl->getType(), type);
      text += llvm::formatv("static const struct C2TCStaticKey {0} = {{0}; "
                            "if (c2tc_static_begin(&_Const {0})) {{ "
                            "c2tc_static_store(&_Const {0}, {1}); "
                            "c2tc_static_complete(&_Const {0}); }\n",
                            key, BoxValue(decl->getType(), type, *initial))
                  .str();
      continue;
    }
    if (object->storage == ObjectStorage::Managed)
      AlignArrayInitializer(*decl, *initial);
    if (!text.empty())
      text += ' ';
    text += ObjectDefinition(*object, std::move(type), std::move(*initial));
  }
  if (text.empty() && group.initialize_only)
    return std::string(";");
  return text;
}

std::string Emitter::ObjectDefinition(const ObjectInfo &object,
                                      std::string type, std::string initial,
                                      std::string name) {
  if (object.storage == ObjectStorage::Managed) {
    support_.RequireHeader("rc.th");
    if (initial.empty())
      initial = GetDefaultAsString(object.decl->getType(), type);
    initial = BoxValue(object.decl->getType(), type, initial);
    type = "Value<" + type + ">";
  }
  const bool is_const = !hoisted_.contains(object.decl) &&
                        object.decl->getType().isConstQualified();
  const bool native_static =
      object.storage == ObjectStorage::Direct && object.decl->isStaticLocal();
  auto text = llvm::formatv("{0}{1}{2}{3} {4}", native_static ? "static " : "",
                            is_const ? "const " : "",
                            native_static &&
                                    object.decl->getType().isVolatileQualified()
                                ? "volatile "
                                : "",
                            type, name.empty() ? Name(object.decl) : name)
                  .str();
  if (object.native_array)
    text += llvm::formatv("[{0}]",
                          names_.context()
                              .getAsConstantArrayType(object.decl->getType())
                              ->getSize()
                              .getLimitedValue())
                .str();
  if (object.decl->hasAttr<clang::UnusedAttr>())
    text += " __attribute__((unused))";
  if (!initial.empty())
    text += " = " + initial;
  return text + ';';
}

llvm::Expected<std::string>
Emitter::EmitHoistedDecls(llvm::ArrayRef<const ObjectInfo *> objects) {
  std::string text;
  for (auto *object : objects) {
    auto source_type = object->decl->getType().getCanonicalType();
    auto type = object->native_array ? ArrayElementType(source_type)
                                     : GetUnboxedTypeAsString(source_type);
    std::string initial;
    // Fixed-size storage exists on block entry even when a case or goto
    // skips the declaration. Explicit initializers still run in place.
    if (!object->native_array && source_type->isConstantArrayType()) {
      auto array = EmitFixedArrayInitializer(source_type, nullptr, {});
      if (!array)
        return array.takeError();
      initial = std::move(*array);
    } else if (source_type->isPointerType() || OwnedRecord(source_type)) {
      initial = GetDefaultAsString(source_type, type);
    }
    text +=
        ObjectDefinition(*object, std::move(type), std::move(initial)) + "\n";
  }
  return text;
}

// 暂存返回值，由目标编译器完成作用域清理。
llvm::Expected<std::string> Emitter::Render(ReturnValue result,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto *expr = result.statement->getRetValue();
  auto value = Operand(expr, edits);
  if (!value)
    return value.takeError();
  const auto number = next_return_++;
  auto name = std::string("__c2tc_return");
  if (number)
    name += '_' + std::to_string(number + 1);
  auto text = expr->getType()->isVoidType()
                  ? *value + "; return"
                  : llvm::formatv("{0} {1} = {2}; return {3}",
                                  GetUnboxedTypeAsString(expr->getType()), name,
                                  std::move(*value), name)
                        .str();
  return result.wrap ? "{ " + text + "; }" : text;
}

llvm::Expected<std::string> Emitter::Render(const ScopeStorage &storage,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  std::string text = "{\n";
  if (storage.case_entry)
    text += CaseScopeLabel(*storage.case_entry) + ":;\n";
  if (storage.goto_resume)
    text += "unsigned int " + CaseResumeName(*storage.goto_resume) + " = 0;\n";
  if (storage.owns_jump)
    text += "unsigned int __c2tc_jump = 0;\n";
  if (storage.owns_nested_jump)
    text += "unsigned int __c2tc_nested_jump = 0;\n";
  if (storage.owns_switch_continue)
    text += "_Bool __c2tc_switch_continue = 0;\n";
  if (storage.owns_varargs) {
    text += "Value<FixedArray<VaArg>> __c2tc_varargs_owner = "
            "Rc<RefCell<FixedArray<VaArg>>>::new("
            "RefCell<FixedArray<VaArg>>::new(__c2tc_varargs));\n";
  }
  for (auto *decl : storage.global_caches) {
    support_.RequireHeader("static_storage.th");
    auto type = GetUnboxedTypeAsString(decl->getType());
    auto name = GlobalCache(decl);
    text += llvm::formatv("Weak<RefCell<{0}>> {1} = {{ .ptr = nullptr };\n",
                          type, name)
                .str();
  }
  for (auto *param : storage.managed) {
    auto type = GetUnboxedTypeAsString(param->getType());
    text +=
        llvm::formatv("{0}Value<{1}> {2} = {3};\n",
                      param->getType().isConstQualified() ? "const " : "", type,
                      names_.GetName(param),
                      BoxValue(param->getType(), type, ParameterName(param)))
            .str();
  }
  for (auto *param : storage.rows)
    text += row_bounds_.lookup(param);
  for (auto *literal : storage.literals) {
    support_.RequireHeader("expr.th");
    auto type = GetUnboxedTypeAsString(literal->getType().getCanonicalType());
    text +=
        llvm::formatv("Option<Value<{0}>> {1} = Option<Value<{2}>>::None();\n",
                      type, LiteralName(literal), type)
            .str();
  }
  if (storage.selector) {
    auto value = Operand(storage.selector, edits);
    if (!value)
      return value.takeError();
    text += llvm::formatv("{0} __c2tc_selector = {1};\n",
                          GetUnboxedTypeAsString(storage.selector->getType()),
                          *value)
                .str();
  }
  auto hoisted = EmitHoistedDecls(storage.hoisted);
  if (!hoisted)
    return hoisted.takeError();
  text += *hoisted;
  for (const auto &transfer : storage.case_transfers) {
    const auto state = CaseResumeName(transfer.selection);
    text +=
        llvm::formatv("if ({0} == {1}) {{ ", state, transfer.branch + 1).str();
    if (transfer.next_scope)
      text += "goto " + CaseScopeLabel(*transfer.next_scope);
    else if (transfer.goto_target)
      text += state + " = 0; goto " + names_.GetName(transfer.goto_target);
    else
      text += "goto " + CaseLabel(transfer.selection, transfer.branch);
    text += "; }\n";
  }
  if (storage.block_preamble)
    return text;
  auto original =
      storage.selector
          ? SwitchWithCapturedSelector(range, *storage.selector, edits)
          : source_.Compose(range, edits);
  if (!original)
    return original.takeError();
  return text + *original + "\n}";
}

llvm::Expected<std::string>
Emitter::SwitchWithCapturedSelector(clang::CharSourceRange range,
                                    const clang::Expr &selector,
                                    llvm::ArrayRef<SourceEdit> edits) {
  auto selected = source_.Locate(
      clang::CharSourceRange::getTokenRange(selector.getSourceRange()));
  if (!selected)
    return selected.takeError();
  auto begin = selector.getBeginLoc();
  auto end = begin.getLocWithOffset(selected->bytes.getLength());
  auto before = Compose(
      clang::CharSourceRange::getCharRange(range.getBegin(), begin), edits);
  if (!before)
    return before.takeError();
  auto after =
      Compose(clang::CharSourceRange(clang::SourceRange(end, range.getEnd()),
                                     range.isTokenRange()),
              edits);
  if (!after)
    return after.takeError();
  return *before + "__c2tc_selector" + *after;
}

llvm::Expected<std::string> Emitter::Render(const clang::ForStmt *loop,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto init =
      clang::CharSourceRange::getTokenRange(loop->getInit()->getSourceRange());
  std::vector<SourceEdit> remaining(edits.begin(), edits.end());
  for (auto &edit : remaining)
    if (edit.range.getAsRange() == init.getAsRange()) {
      auto declarations = std::exchange(edit.text, ";");
      auto body = source_.Compose(range, remaining);
      if (!body)
        return body.takeError();
      return "{ " + declarations + " " + *body + " }";
    }
  return llvm::createStringError(
      llvm::inconvertibleErrorCode(),
      "[C2TC-INTERNAL] missing owned loop initializer");
}
} // namespace cpp2rust::converter2::emit

namespace cpp2rust::converter2 {
llvm::Expected<std::string> EmitUnit(const UnitAnalysis &unit,
                                     const UnitPlan &plan, const Source &source,
                                     const RuleRegistry &rules, Names &names) {
  return emit::Emitter(source, rules, names, unit, plan)
      .Run(unit.input, plan.edits);
}

llvm::Expected<TrustCOutputs>
EmitFiles(const UnitAnalysis &unit, const UnitPlan &plan, const Source &source,
          const RuleRegistry &rules, Names &names, const TrustCFiles &layout) {
  TrustCOutputs outputs;
  std::set<std::filesystem::path> included;
  emit::PrivatePointerReprs private_reprs{layout};
  for (const auto &[path, parts] : layout.files()) {
    for (const auto &part : parts) {
      if (auto *child = std::get_if<std::filesystem::path>(&part))
        included.insert((path.parent_path() / *child).lexically_normal());
      else {
        const auto range = std::get<clang::tooling::Range>(part);
        if (range.getLength() != 0)
          private_reprs.source_files.emplace(range.getOffset(), path);
      }
    }
  }
  // A record defined in a private header can also supply wrappers for other
  // files. Select an implementation unit that includes its definition.
  for (const auto &entry : layout.files()) {
    const auto &path = entry.first;
    auto visit = [&](auto &&self, const std::filesystem::path &file) -> void {
      if (!private_reprs.including_files[file].insert(path).second)
        return;
      for (const auto &part : layout.files().at(file))
        if (auto *include = std::get_if<std::filesystem::path>(&part))
          self(self, (file.parent_path() / *include).lexically_normal());
    };
    visit(visit, path);
  }
  std::set<std::string> shared_support;
  for (bool include : {true, false})
    for (const auto &[path, parts] : layout.files()) {
      if (included.contains(path) != include)
        continue;
      auto text = emit::Emitter(source, rules, names, unit, plan)
                      .RunFile(path, parts, unit.input, plan.edits,
                               shared_support, include, &private_reprs);
      if (!text)
        return text.takeError();
      outputs.emplace(path, std::move(*text));
    }
  for (const auto &[path, providers] : private_reprs.providers) {
    auto &text = outputs.at(path);
    text += "\n#include \"void.th\"\n";
    for (const auto &[name, provider] : providers)
      text += provider.declaration + provider.definition;
  }
  return outputs;
}
} // namespace cpp2rust::converter2
