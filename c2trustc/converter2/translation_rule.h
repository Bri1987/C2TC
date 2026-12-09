#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <llvm/Support/Error.h>
#include <llvm/Support/JSON.h>

#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cpp2rust::converter2::TranslationRule {

struct TextFragment {
  std::string text;
};

struct PlaceholderFragment {
  unsigned n; // "a0", "a1", ...
};

struct VaArgsFragment {};

using BodyFragment =
    std::variant<TextFragment, PlaceholderFragment, VaArgsFragment>;

struct TypeInfo {
  std::string type;
  bool is_refcount_pointer = false;
  bool is_unsafe_pointer = false;
  // TrustC 目标类型的声明头；表达式输出阶段按实际使用收集。
  std::string include = {};

  bool is_pointer() const { return is_refcount_pointer || is_unsafe_pointer; }
};

enum class ArrayArgument { Value, Read, Write };

struct ArrayBorrow {
  std::string function;
  std::vector<ArrayArgument> params;
  bool discard_result;
};

struct ExprRule {
  std::vector<TypeInfo> params;
  TypeInfo return_type;
  std::vector<BodyFragment> body;
  bool multi_statement = false;
  bool is_extern = false;
  bool returns_place = false;
  // 真实目标函数承担 C 的实参求值边界；内联正文须先保存源调用的参数值。
  bool is_function_call = false;
  bool is_unsafe_call = false;
  // Optional safe entry taking immutable borrows of all checked Ptr arguments.
  std::string borrowed_function = {};
  std::optional<ArrayBorrow> array_borrow = {};
  // Header declaring the target wrapper.
  std::string include = {};
  bool usesVaArgs() const;
  bool canCallDirectly(size_t argument_count,
                       bool has_variadic_pack = false) const;
};

struct TypeRule {
  std::string initializer;   // Target initializer expression
  std::string native_record; // Native C tag underlying a target alias.
  std::string byte_repr;     // Target ByteRepr provider type.
  unsigned generic = 0;
  bool owned_record = false;
  TypeInfo type_info;
};

llvm::Expected<ExprRule> ParseExprRuleJSON(const llvm::json::Object &obj);

TypeRule ParseTypeRuleJSON(const llvm::json::Object &obj);
} // namespace cpp2rust::converter2::TranslationRule
