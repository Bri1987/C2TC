// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/translation_rule.h"

#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/JSON.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace cpp2rust::converter2::TranslationRule {

namespace {

TypeInfo ParseTypeInfoJSON(const llvm::json::Object &obj) {
  TypeInfo info;
  if (auto header = obj.getString("include"))
    info.include = header->str();
  if (auto ty = obj.getString("type"))
    info.type = ty->str();
  if (auto v = obj.getBoolean("is_refcount_pointer"))
    info.is_refcount_pointer = *v;
  if (auto v = obj.getBoolean("is_unsafe_pointer"))
    info.is_unsafe_pointer = *v;
  assert(!(info.is_refcount_pointer && info.is_unsafe_pointer));
  return info;
}

llvm::Expected<std::vector<BodyFragment>>
ParseBodyFragmentsJSON(const llvm::json::Array &arr) {
  std::vector<BodyFragment> result;
  for (auto &frag : arr) {
    auto *frag_obj = frag.getAsObject();
    if (!frag_obj)
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "expected a rule body fragment object");
    if (auto str = frag_obj->getString("text")) {
      result.push_back(TextFragment{str->str()});
    } else if (auto *ph = frag_obj->getObject("placeholder")) {
      const auto index = ph->getInteger("arg");
      if (!index || !std::in_range<unsigned>(*index))
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "invalid rule argument index");
      // Previously generated TrustC rules wrote "access": "move".
      const auto access = ph->getString("access");
      if (ph->get("access") && (!access || *access != "move"))
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "unsupported rule argument access");
      result.push_back(PlaceholderFragment{static_cast<unsigned>(*index)});
    } else if (frag_obj->get("va_args")) {
      result.push_back(VaArgsFragment{});
    } else {
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "unsupported rule body fragment: %s",
                                     llvm::formatv("{0}", frag).str().c_str());
    }
  }
  return result;
}

} // namespace

bool ExprRule::usesVaArgs() const {
  return std::ranges::any_of(body, [](const BodyFragment &frag) {
    return std::holds_alternative<VaArgsFragment>(frag);
  });
}

bool ExprRule::canCallDirectly(size_t argument_count,
                               bool has_variadic_pack) const {
  if (!is_function_call || multi_statement || body.empty())
    return false;
  std::vector<bool> used(argument_count);
  bool pack_used = false;
  return std::ranges::all_of(
             body,
             [&](const auto &fragment) {
               if (const auto *arg =
                       std::get_if<PlaceholderFragment>(&fragment)) {
                 if (arg->n >= used.size() || used[arg->n])
                   return false;
                 used[arg->n] = true;
                 return true;
               }
               if (std::holds_alternative<VaArgsFragment>(fragment)) {
                 if (!has_variadic_pack || pack_used)
                   return false;
                 pack_used = true;
                 return true;
               }
               return std::holds_alternative<TextFragment>(fragment);
             }) &&
         pack_used == has_variadic_pack &&
         std::ranges::all_of(used, [](bool used) { return used; });
}

llvm::Expected<ExprRule> ParseExprRuleJSON(const llvm::json::Object &obj) {
  ExprRule ir;
  if (auto header = obj.getString("include"))
    ir.include = header->str();

  if (auto *params = obj.getObject("params")) {
    for (auto &[key, val] : *params) {
      if (auto *param_obj = val.getAsObject()) {
        size_t id = atoi(llvm::StringRef(key).data() + 1);
        ir.params.resize(std::max(ir.params.size(), id + 1));
        ir.params[id] = ParseTypeInfoJSON(*param_obj);
      }
    }
  }

  if (auto *rt = obj.getObject("return_type")) {
    ir.return_type = ParseTypeInfoJSON(*rt);
  }

  if (auto ms = obj.getBoolean("multi_statement")) {
    ir.multi_statement = *ms;
  }

  if (auto v = obj.getBoolean("is_extern")) {
    ir.is_extern = *v;
  }

  if (auto v = obj.getBoolean("is_function_call")) {
    ir.is_function_call = *v;
  }
  if (auto v = obj.getBoolean("is_unsafe_call"))
    ir.is_unsafe_call = *v;
  if (auto entry = obj.getString("borrowed_function"))
    ir.borrowed_function = entry->str();
  if (auto *body = obj.getArray("body")) {
    auto fragments = ParseBodyFragmentsJSON(*body);
    if (!fragments)
      return fragments.takeError();
    ir.body = std::move(*fragments);
  }
  ir.returns_place = obj.getBoolean("returns_place").value_or(false);
  if (ir.returns_place &&
      (ir.is_extern || ir.is_unsafe_call ||
       !ir.return_type.is_refcount_pointer ||
       !std::string_view(ir.return_type.type).starts_with("Ptr<") ||
       !ir.params.empty() || !ir.canCallDirectly(0)))
    return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                   "invalid place rule");
  if (const auto *array = obj.getObject("array_borrow")) {
    auto function = array->getString("function");
    const auto *params = array->getArray("params");
    auto discard = array->getBoolean("discard_result");
    if (!function || function->empty() || !params || !discard || ir.is_extern ||
        ir.is_unsafe_call || params->size() != ir.params.size() ||
        !ir.canCallDirectly(params->size()) ||
        (*discard && !ir.return_type.is_refcount_pointer))
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "invalid array borrow rule");
    ArrayBorrow borrow{function->str(), {}, *discard};
    for (const auto &param : *params) {
      auto mode = llvm::StringSwitch<std::optional<ArrayArgument>>(
                      param.getAsString().value_or(""))
                      .Case("value", ArrayArgument::Value)
                      .Case("read", ArrayArgument::Read)
                      .Case("write", ArrayArgument::Write)
                      .Default(std::nullopt);
      if (!mode)
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "invalid array borrow argument mode");
      borrow.params.push_back(*mode);
    }
    if (std::ranges::all_of(borrow.params, [](auto mode) {
          return mode == ArrayArgument::Value;
        }))
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "array borrow rule needs a borrowed argument");
    ir.array_borrow = std::move(borrow);
  }

  return ir;
}

TypeRule ParseTypeRuleJSON(const llvm::json::Object &obj) {
  TypeRule rule;
  if (auto init = obj.getString("init"))
    rule.initializer = init->str();
  if (auto repr = obj.getString("byte_repr"))
    rule.byte_repr = repr->str();
  rule.owned_record = obj.getBoolean("owned_record").value_or(false);
  if (auto record = obj.getString("native_record"))
    rule.native_record = record->str();
  if (auto generic = obj.getInteger("generic"))
    rule.generic = *generic;
  rule.type_info = ParseTypeInfoJSON(obj);
  return rule;
}

} // namespace cpp2rust::converter2::TranslationRule
