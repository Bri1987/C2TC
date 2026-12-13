#include <llvm/Support/FormatVariadic.h>

#include "converter2/ast_helpers.h"
#include "converter2/emit/emitter.h"
#include "converter2/rules/registry.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2::emit {
std::string Emitter::GetUnboxedTypeAsString(clang::QualType type) {
  if (type.isVolatileQualified()) {
    auto base = GetUnboxedTypeAsString(type.getUnqualifiedType());
    if (type->isPointerType() && rules_.IsNativePointer(type))
      return base + " volatile";
    return "volatile " + base;
  }
  if (type->isPointerType() && !type->isFunctionPointerType())
    if (const auto *rule = rules_.GetTypeRule(type);
        rule && (rule->type_info.is_unsafe_pointer ||
                 rule->type_info.is_refcount_pointer)) {
      if (!rule->type_info.include.empty())
        support_.RequireHeader(rule->type_info.include);
      return rule->type_info.type;
    }
  if (IsVaCursorType(names_.context(), type)) {
    support_.RequireHeader("va_args.th");
    return "Ptr<VaArg>";
  }
  if (type->isFunctionPointerType())
    return ConvertFunctionPointerType(type);
  if (const auto *array = names_.context().getAsArrayType(type)) {
    support_.RequireHeader("rc.th");
    return llvm::formatv("FixedArray<{0}>",
                         GetUnboxedTypeAsString(array->getElementType()))
        .str();
  }
  if (type->isPointerType()) {
    if (type->isVoidPointerType()) {
      support_.RequireHeader("void.th");
      return "AnyPtr";
    }
    support_.RequireHeader("rc.th");
    auto element = type->getPointeeType();
    if (auto *row = names_.context().getAsVariableArrayType(element))
      element = row->getElementType();
    return llvm::formatv("Ptr<{0}>", GetUnboxedTypeAsString(element)).str();
  }
  if (type->isBooleanType())
    return "_Bool";
  if (auto *tag = type->getAs<clang::EnumType>()) {
    if (const auto *rule = rules_.GetTypeRule(type)) {
      support_.RequireHeader(rule->type_info.include);
      return rule->type_info.type;
    }
    return "enum " + EnumName(tag->getDecl());
  }
  if (auto *record = type->getAsRecordDecl()) {
    if (const auto *rule = rules_.GetTypeRule(type);
        rule && (rule->owned_record || rules_.GetNativeRecordRule(type))) {
      support_.RequireHeader(rule->type_info.include);
      return rule->type_info.type;
    }
    // As in Converter::EmitOpaqueRecords, Ptr needs a complete internal
    // type. A source opaque record cannot be read, sized or allocated.
    if (!record->getDefinition() && record->getIdentifier() &&
        IsUserDefinedDecl(record)) {
      auto name = std::string(record->isUnion() ? "union " : "struct ") +
                  Name(record->getCanonicalDecl());
      support_.RequireOpaqueType(name);
      return name;
    }
    const bool owned = OwnedRecord(type);
    if (owned || record->getIdentifier() ||
        moved_records_.contains(record->getCanonicalDecl()))
      return (owned               ? ""
              : record->isUnion() ? "union "
                                  : "struct ") +
             names_.GetName(record->getCanonicalDecl());
    if (auto *alias = record->getTypedefNameForAnonDecl())
      return names_.GetName(alias->getCanonicalDecl());
  }
  return printer_.ToString(type.getUnqualifiedType());
}

// A rule may map the pointee type, as with FILE* and Ptr<CFile>.
std::string Emitter::ConvertPointeeType(clang::QualType type) {
  auto pointer = GetUnboxedTypeAsString(type);
  auto element = llvm::StringRef(pointer).trim();
  if (element.consume_front("Ptr<") && element.consume_back(">"))
    return element.trim().str();
  return GetUnboxedTypeAsString(type->getPointeeType());
}

void Emitter::ForwardSignatureType(clang::QualType type) {
  if (IsVaCursorType(names_.context(), type))
    return;
  if (auto *array = names_.context().getAsArrayType(type))
    return ForwardSignatureType(array->getElementType());
  if (type->isPointerType() && !type->isFunctionPointerType())
    return ForwardSignatureType(type->getPointeeType());
  if (auto *record = type->getAsRecordDecl()) {
    if (rules_.GetNativeRecordRule(type))
      return;
    auto name = Name(record->getCanonicalDecl());
    support_.AddFunctionTypeForward(
        llvm::formatv(
            "{0}{1} {2};\n", OwnedRecord(type) ? "_Owned " : "",
            record->isUnion() && !OwnedRecord(type) ? "union" : "struct", name)
            .str());
  } else if (auto *enumeration = type->getAs<clang::EnumType>()) {
    auto *decl = enumeration->getDecl();
    support_.AddFunctionTypeForward(
        llvm::formatv("enum {0}: {1};\n", EnumName(decl),
                      GetUnboxedTypeAsString(decl->getIntegerType()))
            .str());
  }
}

// A shared typedef keeps the safety-qualified prototype identical at
// declarations and uses.
std::string Emitter::ConvertFunctionPointerType(clang::QualType type) {
  auto canonical = type.getCanonicalType().getUnqualifiedType();
  auto [it, inserted] = function_type_names_.try_emplace(canonical);
  if (!inserted)
    return it->second;
  auto name = names_.FunctionPointerName(canonical);
  it->second = name;
  auto *prototype =
      canonical->getPointeeType()->castAs<clang::FunctionProtoType>();
  auto native = native_format_types_.find(prototype);
  std::string parameters;
  for (const auto &param : llvm::enumerate(prototype->param_types())) {
    const auto i = param.index();
    const auto parameter = param.value();
    ForwardSignatureType(parameter);
    if (!parameters.empty())
      parameters += ", ";
    parameters += native != native_format_types_.end() && i == native->second
                      ? "const char *_Borrow"
                      : GetUnboxedTypeAsString(parameter);
  }
  if (prototype->isVariadic()) {
    if (!parameters.empty())
      parameters += ", ";
    parameters +=
        native == native_format_types_.end() ? VariadicPackType() : "...";
  }
  auto result = prototype->getReturnType();
  ForwardSignatureType(result);
  std::string attribute;
  if (native != native_format_types_.end())
    attribute = llvm::formatv("__attribute__((format(printf, {0}, {1}))) ",
                              native->second + 1, native->second + 2)
                    .str();
  support_.AddFunctionTypedef(
      llvm::formatv("typedef {0}_Safe {1} (*{2})({3});\n", attribute,
                    GetUnboxedTypeAsString(result), name,
                    parameters.empty() ? "void" : parameters)
          .str());
  return name;
}

bool Emitter::OwnedRecord(clang::QualType type) const {
  const auto *record = type->getAsRecordDecl();
  return record && types_.lookup(llvm_compat::CanonicalTagType(names_.context(),
                                                               record)) ==
                       ValueRepresentation::OwnedRecord;
}

bool Emitter::OwnsValue(clang::QualType type) const {
  return (type->isPointerType() && !type->isFunctionPointerType() &&
          !rules_.IsNativePointer(type)) ||
         type->isArrayType() || IsVaCursorType(names_.context(), type) ||
         OwnedRecord(type);
}

// As in Converter::RequiresBorrowedFunctionCopy, TrustC loses ownership
// qualifiers when a function pointer is returned through a generic value.
bool Emitter::RequiresBorrowedFunctionCopy(clang::QualType type) const {
  if (!type->isFunctionPointerType())
    return false;
  const auto *prototype =
      type->getPointeeType()->castAs<clang::FunctionProtoType>();
  auto owned = [](clang::QualType type) {
    return type->isPointerType() || type->isRecordType();
  };
  return prototype->isVariadic() || owned(prototype->getReturnType()) ||
         std::ranges::any_of(prototype->param_types(), owned);
}

std::string Emitter::EnumName(const clang::EnumDecl *decl) {
  return names_.GetName(decl->getCanonicalDecl());
}

std::string Emitter::Name(const clang::NamedDecl *decl) {
  if (decl->getIdentifier() &&
      names_.context().getSourceManager().isInSystemHeader(
          decl->getLocation()) &&
      !IsUserDefinedDecl(decl))
    return decl->getName().str();
  if (const auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl);
      fn && HasArgvEntry(*fn))
    return "__c2tc_main";
  if (const auto *var = clang::dyn_cast<clang::VarDecl>(decl);
      var && hoisted_.contains(var))
    return names_.Helper(names_.GetName(var) + "_local",
                         "hoisted:" + names_.GetID(var));
  return names_.GetName(decl);
}

llvm::Expected<std::string> Emitter::Render(const clang::NamedDecl *decl,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit>) {
  auto name = Name(decl);
  if (name == decl->getName()) {
    auto original = source_.Read(range);
    if (!original)
      return original.takeError();
    return original->str();
  }
  return name;
}

// A C return declarator such as int (*f(void))(int) wraps the function
// name. Its result has no independently replaceable source range.
std::string Emitter::FunctionDeclarator(const Signature &signature) {
  const auto *decl = signature.decl;
  std::string text;
  if (decl->getStorageClass() == clang::SC_Static)
    text = "static ";
  else if (decl->getStorageClass() == clang::SC_Extern)
    text = "extern ";
  if (decl->isInlineSpecified())
    text += "inline ";
  llvm::raw_string_ostream attributes(text);
  for (const auto *attr : decl->attrs())
    if (!attr->isImplicit() && !IsSourceOnlyFunctionAttribute(attr) &&
        !(signature.relax_inline &&
          clang::isa<clang::AlwaysInlineAttr>(attr))) {
      attr->printPretty(attributes, names_.context().getPrintingPolicy());
      attributes << ' ';
    }
  text +=
      GetUnboxedTypeAsString(decl->getReturnType()) + ' ' + Name(decl) + '(';
  std::string parameters;
  for (auto *param : decl->parameters()) {
    if (!parameters.empty())
      parameters += ", ";
    auto *object = signature.body ? signature.body->FindObject(param) : nullptr;
    parameters += ParameterText(param, object && object->storage ==
                                                     ObjectStorage::Managed);
  }
  if (decl->isVariadic()) {
    if (!parameters.empty())
      parameters += ", ";
    parameters += VariadicPackType() + " __c2tc_varargs";
  }
  return text + (parameters.empty() ? "void" : parameters) + ") ";
}

// 保留枚举体原文，补上名字和底层类型。
llvm::Expected<std::string> Emitter::Render(const clang::EnumDecl *decl,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto text = source_.Compose(range, edits);
  if (!text)
    return text.takeError();
  if (!decl->getIdentifier()) {
    auto keyword = source_.Read(
        clang::CharSourceRange::getTokenRange(decl->getBeginLoc()));
    if (!keyword)
      return keyword.takeError();
    text->insert(keyword->size(), " " + EnumName(decl));
  }
  if (!decl->isFixed())
    *text += ": " +
             GetUnboxedTypeAsString(decl->getDefinition()->getIntegerType()) +
             " ";
  return text;
}

// Instantiate the pointer codec alongside the private record's complete
// definition. Header users only need the layout of Ptr<T> itself.
std::string Emitter::PointerReprProvider(clang::QualType pointee,
                                         const std::string &element,
                                         std::string direct) {
  auto owner = PrivatePointeeOwner(pointee);
  if (!owner)
    return direct;
  const auto *record = pointee->getAsRecordDecl();
  ForwardSignatureType(pointee);
  const auto name = RecordReprName(*record) + "_pointer";
  const auto guard = "__C2TC_DEFINED_" + name;
  const auto signature =
      llvm::formatv(
          "_Safe C2TCByteRepr<Ptr<{0}>> {1}::ops(const This *_Borrow this)",
          element, name)
          .str();
  auto declaration =
      llvm::formatv("#ifndef {0}\n#define {0}\ntypedef struct {1} {{ unsigned "
                    "char unused; } {1};\n{2};\n#endif\n",
                    guard, name, signature)
          .str();
  support_.AddPrivateReprDeclaration(declaration);
  private_reprs_->providers[*owner].try_emplace(
      name, PrivatePointerReprs::Provider{
                std::move(declaration),
                llvm::formatv("{0} {{ return c2tc_byte_repr_ops<{1}>(); }\n",
                              signature, direct)
                    .str()});
  return name;
}

std::string Emitter::GetByteReprProvider(clang::QualType type,
                                         std::string stored_type) {
  if (type->isFunctionPointerType())
    return "C2TCFunctionPointerByteRepr<" + GetUnboxedTypeAsString(type) + ">";
  if (type->isPointerType()) {
    support_.RequireHeader("void.th");
    if (type->isVoidPointerType())
      return "C2TCAnyPointerByteRepr<AnyPtr>";
    auto pointee = type->getPointeeType();
    auto element = ConvertPointeeType(type);
    return PointerReprProvider(
        pointee, element,
        llvm::formatv("C2TCPointerByteRepr<{0}, {1}>", element,
                      GetByteReprProvider(pointee, element))
            .str());
  }
  if (auto *array = names_.context().getAsIncompleteArrayType(type))
    return "C2TCIncompleteArrayByteRepr<" +
           GetUnboxedTypeAsString(array->getElementType()) + ">";
  if (auto *array = names_.context().getAsConstantArrayType(type)) {
    support_.RequireHeader("libc2tc_macros.th");
    auto size = names_.context().getTypeSizeInChars(type).getQuantity();
    support_.RequireByteSize(size);
    auto element = array->getElementType();
    return llvm::formatv("C2TCArrayByteRepr<{0}, {1}, __c2tc_ByteSize_{2}>",
                         GetUnboxedTypeAsString(element),
                         GetByteReprProvider(element), size)
        .str();
  }
  if (auto *record = type->getAsRecordDecl()) {
    if (const auto *rule = rules_.GetByteReprRule(type)) {
      support_.RequireHeader(rule->type_info.include);
      return rule->byte_repr;
    }
    if (!record->getDefinition() ||
        !byte_records_.contains(record->getDefinition()))
      return "C2TCOpaqueByteRepr<" +
             (stored_type.empty() ? GetUnboxedTypeAsString(type)
                                  : stored_type) +
             ">";
    return RecordReprName(*record);
  }
  return "C2TCScalarByteRepr<" + GetUnboxedTypeAsString(type) + ">";
}

// 调用方先确认类型支持字节表示。
std::string Emitter::ByteRepr(clang::QualType type) {
  support_.RequireHeader("reinterpret.th");
  return "c2tc_byte_repr_ops<" + GetByteReprProvider(type) + ">()";
}

std::string Emitter::BorrowByteRepr(const std::string &repr) {
  support_.RequireHeader("libc2tc_macros.th");
  return "C2TC_BORROW_BYTE_REPR(" + repr + ")";
}

std::string Emitter::LayoutType(const clang::RecordDecl &record) {
  auto *decl = record.getCanonicalDecl();
  auto type = llvm_compat::CanonicalTagType(names_.context(), decl);
  if (const auto *rule = rules_.GetTypeRule(type);
      rule && (rule->owned_record || rules_.GetNativeRecordRule(type)))
    return GetUnboxedTypeAsString(type);
  return Name(decl);
}

std::string Emitter::RecordReprName(const clang::RecordDecl &record) {
  return names_.Helper(Name(record.getCanonicalDecl()) + "_repr",
                       "record-repr:" +
                           names_.GetID(record.getCanonicalDecl()));
}

// 沿用 Converter / ConverterRefCount::GetDefaultAsString 的默认值选择。
std::string Emitter::GetDefaultAsString(clang::QualType type,
                                        const std::string &name) {
  if (types_.lookup(type) == ValueRepresentation::MappedPointer ||
      OwnedRecord(type))
    if (const auto *rule = rules_.GetTypeRule(type);
        rule && !rule->initializer.empty())
      return rule->initializer;
  if (IsVaCursorType(names_.context(), type))
    return name + "::null()";
  if (type->isFunctionPointerType() || rules_.IsNativePointer(type))
    return "nullptr";
  if (type->isVoidPointerType())
    return "c2tc_any_null()";
  if (type->isPointerType())
    return name + "::null()";
  if (OwnedRecord(type))
    return name + "::default_value()";
  // Empty aggregate initialization zeroes fields without converting an
  // explicit integer initializer to the type of the first field.
  if (type->isRecordType())
    return "((" + name + "){})";
  return "((" + name + ")0)";
}

std::string Emitter::ParameterName(const clang::ParmVarDecl *param) const {
  return "__c2tc_arg_" + std::to_string(param->getFunctionScopeIndex());
}

std::string Emitter::VariadicPackType() {
  support_.RequireHeader("va_args.th");
  return "FixedArray<VaArg>";
}

std::string Emitter::ParameterText(const clang::ParmVarDecl *decl,
                                   bool managed) {
  auto text = GetUnboxedTypeAsString(decl->getType());
  if (!managed && decl->getType().isConstQualified())
    text = "const " + text;
  if (!managed && decl->getType().isVolatileQualified())
    text = "volatile " + text;
  if (decl->getIdentifier())
    text += " " + (managed ? ParameterName(decl) : names_.GetName(decl));
  if (decl->hasAttr<clang::UnusedAttr>())
    text += " __attribute__((unused))";
  return text;
}

llvm::Expected<std::string> Emitter::Render(CTypeTest test,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto index = Operand(test.index, edits);
  if (!index)
    return index.takeError();
  support_.RequireHeader("cctype/cctype.th");
  return llvm::formatv("refcount_ctype_test({0}, {1})", *index, test.mask)
      .str();
}

llvm::Expected<std::string> Emitter::Render(DeducedType deduced,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  auto type = GetUnboxedTypeAsString(deduced.type);
  return deduced.type.isConstQualified() ? "const " + type : type;
}

llvm::Expected<std::string> Emitter::Render(clang::QualType type,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  return GetUnboxedTypeAsString(type);
}

llvm::Expected<std::string> Emitter::Render(const PointerTypedefs &group,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  std::string text;
  for (auto *alias : group.declarations) {
    auto type = alias->getUnderlyingType();
    if (type->isPointerType()) {
      auto element = type->getPointeeType();
      if (auto *record = element->getAsRecordDecl();
          record && !record->getParentFunctionOrMethod() &&
          OwnedRecord(element))
        ForwardSignatureType(element);
    }
    if (OwnedRecord(type) && GetUnboxedTypeAsString(type) == Name(alias))
      continue;
    if (!text.empty())
      text += "; ";
    text += llvm::formatv("typedef {0}{1} {2}",
                          type.isConstQualified() ? "const " : "",
                          GetUnboxedTypeAsString(type), Name(alias))
                .str();
  }
  return text;
}

llvm::Expected<std::string> Emitter::Render(ArrayExtent extent,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  return std::to_string(extent.length);
}

std::string Emitter::ArrayElementType(clang::QualType type) {
  return GetUnboxedTypeAsString(
      names_.context().getAsArrayType(type)->getElementType());
}

bool Emitter::HasAggregateByteRepr(clang::QualType type) const {
  if (type->isVariableArrayType())
    return false;
  if (type->isPointerType())
    return true;
  if (const auto *array = names_.context().getAsArrayType(type)) {
    auto element = array->getElementType();
    return element->isArithmeticType() || HasAggregateByteRepr(element);
  }
  const auto *record = type->getAsRecordDecl();
  return record && (rules_.GetByteReprRule(type) || !record->getDefinition() ||
                    byte_records_.contains(record->getDefinition()));
}
} // namespace cpp2rust::converter2::emit
