#include <clang/AST/RecordLayout.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/Support/FormatVariadic.h>

#include "converter2/ast_helpers.h"
#include "converter2/emit/emitter.h"
#include "converter2/rules/registry.h"
#include "generator/record.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2::emit {
// FieldPath 只处理字段链；SelectField 负责嵌套下标的单次求值。
std::string Emitter::FieldPath(const AccessInfo &access) {
  std::string path;
  for (const auto &step : access.projection) {
    auto *field = std::get<const clang::FieldDecl *>(step);
    if (HasFieldName(*field)) {
      if (!path.empty())
        path += '.';
      path += Name(field);
    }
  }
  return path;
}

bool Emitter::HasFieldName(const clang::FieldDecl &field) const {
  return field.getIdentifier() || OwnedRecord(llvm_compat::CanonicalTagType(
                                      names_.context(), field.getParent()));
}

llvm::Expected<Emitter::FieldSelection>
Emitter::SelectField(const AccessInfo &access,
                     llvm::ArrayRef<SourceEdit> edits) {
  FieldSelection selection;
  if (!access.has_projected_index) {
    selection.path = FieldPath(access);
    return selection;
  }
  unsigned next = 0;
  bool native_array = false;
  for (const auto &step : access.projection) {
    if (auto *part = std::get_if<const clang::FieldDecl *>(&step)) {
      native_array = !OwnedRecord(llvm_compat::CanonicalTagType(
          names_.context(), (*part)->getParent()));
      if (HasFieldName(**part)) {
        if (!selection.path.empty())
          selection.path += selection.element ? "->" : ".";
        selection.path += Name(*part);
        selection.element = false;
      }
      continue;
    }
    auto *sub = std::get<const clang::ArraySubscriptExpr *>(step);
    auto *index = sub->getIdx();
    auto value = Operand(index, edits);
    if (!value)
      return value.takeError();
    auto offset = "(size_t)(" + *value + ")";
    clang::Expr::EvalResult constant;
    if (!index->EvaluateAsInt(constant, names_.context())) {
      auto name = "__c2tc_field_index_" + std::to_string(next++);
      selection.setup +=
          llvm::formatv("size_t {0} = {1}; ", name, offset).str();
      offset = std::move(name);
    }
    const bool write = access.kind != AccessKind::Read;
    selection.last_index = offset;
    if (native_array) {
      auto *array = names_.context().getAsConstantArrayType(
          sub->getBase()->IgnoreParenImpCasts()->getType());
      if (!array)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "[C2TC-UNSUPPORTED] native projection needs a fixed array");
      support_.RequireHeader("libc2tc_macros.th");
      selection.path +=
          llvm::formatv("[C2TC_NATIVE_ARRAY_INDEX({0}, {1})]",
                        array->getSize().getLimitedValue(), offset)
              .str();
      selection.element = false;
    } else {
      selection.path +=
          llvm::formatv("{0}{1}({2})",
                        selection.path.empty() ? ""
                                               : selection.element ? "->" : ".",
                        write ? "get_mut" : "get", offset)
              .str();
      selection.element = true;
    }
  }
  return selection;
}

std::string Emitter::FieldHelper(const AccessInfo &access) {
  auto *record = access.record->getAsRecordDecl();
  auto stem = Name(record->getCanonicalDecl());
  auto identity = "field:" + names_.GetID(record->getCanonicalDecl());
  for (const auto &step : access.projection) {
    auto *field = std::get<const clang::FieldDecl *>(step);
    if (HasFieldName(*field))
      stem += "_" + Name(field);
    identity += ':' + names_.GetID(field);
  }
  // The field macros emit a family of names. A nested field can have the
  // same spelling as a sibling's generated accessor, such as io.read.
  static constexpr std::string_view suffixes[] = {"_field_type",
                                                  "_element_get",
                                                  "_element_get_mut",
                                                  "_get",
                                                  "_get_mut",
                                                  "_read_callback",
                                                  "_type",
                                                  "_read",
                                                  "_read_value",
                                                  "_is_null_callback",
                                                  "_is_null",
                                                  "_is_null_value",
                                                  "_write",
                                                  "_write_ptr",
                                                  "_array_elem_type",
                                                  "_array_elem"};
  return names_.Helper(stem, identity, suffixes);
}

// Bind the getter, source offset and byte representation once per written
// field. The typed parameter also performs the C assignment conversion.
std::string Emitter::FieldWriter(const AccessInfo &access,
                                 const std::string &helper) {
  auto record = GetUnboxedTypeAsString(access.record);
  auto field = access.place->getType();
  auto type = GetUnboxedTypeAsString(field);
  auto getter = helper + "_get_mut<" + record + ">";
  const bool pointer =
      field->isPointerType() && HasAggregateByteRepr(access.record);
  std::string store;
  if (access.WritesIntegerField() || pointer) {
    // nullptr 无法匹配 C2TCByteRepr<T>，只有这种情况要显式给出 T。
    auto type_arg = pointer ? "" : "<" + type + ">";
    auto repr = pointer ? BorrowByteRepr(ByteRepr(field)) : "nullptr";
    store = llvm::formatv("c2tc_field_write_at{0}(base, {1}, {2}, value, {3})",
                          type_arg, FieldOffset(access), getter, repr)
                .str();
  } else {
    store = "c2tc_field_write(base, " + getter + ", value)";
  }
  return support_.DefineOnce(
      helper + "_write",
      llvm::formatv("static _Safe void {0}_write(const Ptr<{1}> *_Borrow base, "
                    "{2} value) {{{3};}\n",
                    helper, record, type, store)
          .str());
}

llvm::Expected<std::string> Emitter::Render(RecordDefinition record,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  if (record.nested || record.embedded || record.enclosing_function)
    moved_records_.insert(record.decl->getCanonicalDecl());
  if (record.embedded || record.enclosing_function) {
    auto *fn = std::exchange(record.enclosing_function, nullptr);
    const bool embedded = record.embedded;
    record.embedded = false;
    auto definition = Render(record, range, edits);
    if (!definition)
      return definition.takeError();
    auto type = llvm_compat::CanonicalTagType(names_.context(), record.decl);
    auto &definitions = fn ? local_records_[fn] : embedded_records_;
    definitions += *definition + "\n";
    return embedded ? GetUnboxedTypeAsString(type) : std::string();
  }
  const auto *decl = record.decl;
  std::string text;
  auto name = LayoutType(*decl);
  if (!record.owned) {
    const bool packed = decl->hasAttr<clang::PackedAttr>();
    auto source_range =
        packed ? clang::CharSourceRange(
                     {decl->getBraceRange().getBegin(), range.getEnd()},
                     range.isTokenRange())
               : range;
    auto original = Compose(source_range, edits);
    if (!original)
      return original.takeError();
    if (packed)
      original->insert(0, GetUnboxedTypeAsString(llvm_compat::CanonicalTagType(
                              names_.context(), decl)) +
                              " ");
    if (!packed && !decl->getIdentifier() &&
        moved_records_.contains(decl->getCanonicalDecl())) {
      auto keyword = decl->isUnion() ? std::string_view("union")
                                     : std::string_view("struct");
      original->insert(keyword.size(), " " + Name(decl->getCanonicalDecl()));
    }
    if (moved_records_.contains(decl->getCanonicalDecl()) &&
        !original->ends_with(';'))
      *original += ';';
    if (!record.byte_repr) {
      if (record.layout)
        *original += NativeRecordLayout(*decl);
      if (record.variadic)
        *original += VariadicRecord(*decl, record.layout);
      return original;
    }
    text = std::move(*original);
  } else {
    text = "_Owned struct " + name;
    text += decl->isCompleteDefinition() ? " {\n_Public:\n" : ";";
  }
  if (!decl->isCompleteDefinition())
    return record.byte_repr ? text + DeclareByteRepr(*decl, record.owned)
                            : text;
  support_.RequireHeader("rc.th");
  support_.RequireHeader("libc2tc_macros.th");
  if (record.owned) {
    std::string declarations;
    for (auto *child : decl->decls())
      if (auto *nested = clang::dyn_cast<clang::TagDecl>(child);
          nested && nested->isCompleteDefinition()) {
        auto definition = Compose(
            clang::CharSourceRange::getTokenRange(nested->getSourceRange()),
            edits);
        if (!definition)
          return definition.takeError();
        declarations += *definition + ";\n";
      }
    text.insert(0, declarations);
  }
  std::vector<macros::Field> fields;
  const auto &layout = names_.context().getASTRecordLayout(decl);
  if (decl->isUnion()) {
    support_.RequireHeader("va_args.th");
    text += llvm::formatv("FixedArray<unsigned char> __bytes;\n"
                          "~{0}({1} this) {{}\n};\n",
                          name, name)
                .str();
    return text + DeclareByteRepr(*decl, record.owned) +
           llvm::formatv("C2TC_DERIVE_UNION_NAMED({0}, {1}, {2})\n", name,
                         layout.getSize().getQuantity(), RecordReprName(*decl))
               .str();
  }
  const auto char_width = names_.context().getCharWidth();
  bool overwrite_byte = true;
  bool native_arrays = false;
  auto scalar = [&](clang::QualType type) {
    return (type->isIntegerType() || type->isRealFloatingType()) &&
           !type.isVolatileQualified() && !rules_.GetTypeRule(type);
  };
  std::set<const clang::RecordDecl *> pointed_records;
  for (auto *field : decl->fields()) {
    auto source_type = field->getType();
    bool infer_pointer = false;
    if (source_type->isPointerType()) {
      auto pointee = source_type->getPointeeType();
      const auto *target = pointee->getAsRecordDecl();
      // Foreign records can need a mapped or private codec. Only the current
      // record has a known provider here, even if its name was disambiguated.
      const bool self =
          record.owned && target &&
          target->getCanonicalDecl() == decl->getCanonicalDecl() &&
          !rules_.GetByteReprRule(pointee) && !PrivatePointeeOwner(pointee);
      infer_pointer =
          (self || scalar(pointee)) && !source_type.isVolatileQualified() &&
          !rules_.GetTypeRule(source_type) &&
          types_.lookup(source_type) == ValueRepresentation::CheckedPointer;
      if (target && OwnedRecord(pointee) &&
          !target->getParentFunctionOrMethod()) {
        ForwardSignatureType(pointee);
        const auto *definition = target->getDefinition();
        const auto &sm = names_.context().getSourceManager();
        if (record.byte_repr && definition && definition != decl &&
            sm.isBeforeInTranslationUnit(decl->getLocation(),
                                         definition->getLocation()) &&
            pointed_records.insert(definition).second)
          text.insert(0, DeclareByteRepr(*definition, true));
      }
    }
    const bool bit_field = field->isBitField();
    if (bit_field && record.byte_repr && !SupportsBitFieldBytes(*field))
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "[C2TC-UNSUPPORTED] byte representation requires named non-volatile "
          "bit-fields of supported width");
    if (!record.owned)
      if (const auto *array =
              names_.context().getAsConstantArrayType(source_type)) {
        const auto element = array->getElementType();
        const auto width =
            names_.context().getTypeSizeInChars(source_type).getQuantity();
        fields.push_back(
            {Name(field),
             layout.getFieldOffset(field->getFieldIndex()) / char_width,
             static_cast<uint64_t>(width),
             "CArray",
             GetUnboxedTypeAsString(element),
             {},
             {},
             ByteRepr(element)});
        native_arrays = true;
        overwrite_byte = false;
        continue;
      }
    auto storage_type = GetFixedFieldType(*field);
    const bool volatile_field =
        record.owned && source_type.isVolatileQualified();
    if (volatile_field && record.byte_repr)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "[C2TC-UNSUPPORTED] volatile record fields require live storage");
    // Qualify the generated source lvalue accesses, not the storage
    // moved internally by Rc and RefCell.
    auto type = GetUnboxedTypeAsString(
        volatile_field ? source_type.getUnqualifiedType() : source_type);
    auto member = Name(field);
    if (record.owned) {
      text += type + " " + member;
      if (bit_field)
        text += " : " + std::to_string(llvm_compat::BitWidth(*field));
      text += ";\n";
    }
    const auto bit_offset = layout.getFieldOffset(field->getFieldIndex());
    const auto width =
        names_.context().getTypeSizeInChars(storage_type).getQuantity();
    overwrite_byte &= !bit_field && source_type->isBuiltinType() &&
                      source_type->isIntegerType();

    if (!bit_field && (infer_pointer || scalar(source_type))) {
      if (record.byte_repr)
        support_.RequireHeader(infer_pointer ? "void.th" : "reinterpret.th");
      fields.push_back({member, bit_offset / char_width,
                        static_cast<uint64_t>(width),
                        infer_pointer ? "Pointer" : "Value"});
      continue;
    }
    auto initial = ConvertFieldInit(storage_type, nullptr, {});
    if (!initial)
      return initial.takeError();
    auto copy =
        source_type->isIncompleteArrayType()
            ? *initial
            : "this->" + member + (OwnsValue(source_type) ? ".clone()" : "");
    const bool pointer_field = record.byte_repr && source_type->isPointerType() &&
                               !rules_.IsNativePointer(source_type);
    auto kind = bit_field                     ? "BitField"
                : volatile_field              ? "Volatile"
                : source_type->isArrayType()  ? (width ? "Array" : "EmptyArray")
                : source_type->isRecordType() ? "Record"
                : source_type->isFunctionPointerType() ? "FunctionPointer"
                : pointer_field               ? "Pointer"
                                              : "Leaf";
    std::string repr;
    if (record.byte_repr) {
      if (bit_field)
        repr = llvm::formatv("(struct C2TCBitFieldLayout){{{0}, {1}, {2}, {3}}",
                             bit_offset, llvm_compat::BitWidth(*field),
                             names_.context().getTargetInfo().isBigEndian(),
                             source_type->isSignedIntegerOrEnumerationType())
                   .str();
      else
        repr = ByteRepr(storage_type);
    }
    fields.push_back({member, bit_offset / char_width,
                      static_cast<uint64_t>(width), kind, type,
                      std::move(*initial), std::move(copy), std::move(repr)});
  }
  if (record.owned)
    text += llvm::formatv("~{0}({1} this) {{}\n};\n", name, name).str();
  if (record.byte_repr)
    text += DeclareByteRepr(*decl, record.owned);
  const bool separate_search =
      record.layout && !native_arrays && macros::NeedsFieldSearch(fields);
  text += macros::EmitFields(name, fields, separate_search);
  if (record.owned)
    text += llvm::formatv("C2TC_DEFINE_DEFAULT(({0}), __c2tc_{1}_fields)\n"
                          "C2TC_DEFINE_CLONE(({2}), __c2tc_{3}_fields)\n",
                          name, name, name, name)
                .str();
  if (record.layout) {
    if (native_arrays)
      text += NativeRecordLayout(*decl);
    else
      text += llvm::formatv(
                  "C2TC_DEFINE_RECORD(({0}), {1}, __c2tc_{2}_fields{3})\n",
                  name, layout.getSize().getQuantity(), name,
                  separate_search ? "_search" : "")
                  .str();
  }
  if (record.byte_repr)
    text += llvm::formatv("C2TC_DEFINE_RECORD_BYTE_REPR({0}, {1}, "
                          "__c2tc_{2}_fields, {3}{4})\n",
                          name, layout.getSize().getQuantity(), name,
                          RecordReprName(*decl), overwrite_byte ? ", true" : "")
                .str();
  if (record.variadic)
    text += VariadicRecord(*decl, true);
  return text;
}

std::string Emitter::VariadicRecord(const clang::RecordDecl &decl,
                                    bool has_alias) {
  support_.RequireHeader("va_args.th");
  support_.RequireHeader("libc2tc_macros.th");
  auto name = LayoutType(decl);
  std::string text;
  if (!has_alias)
    text = llvm::formatv("\ntypedef {0} {1};\n",
                         GetUnboxedTypeAsString(llvm_compat::CanonicalTagType(
                             names_.context(), &decl)),
                         name)
               .str();
  return text +
         llvm::formatv(
             "\nC2TC_DEFINE_VA_ARG_ATTR(__attribute__((weak)), {0})\n", name)
             .str();
}

std::string Emitter::DeclareByteRepr(const clang::RecordDecl &decl,
                                     bool owned) {
  support_.RequireHeader("libc2tc_macros.th");
  auto name = LayoutType(decl);
  auto guard = "__C2TC_REPR_DECLARE_" + name;
  auto text = llvm::formatv("\n#ifndef {0}\n#define {1}\n", guard, guard).str();
  if (!owned)
    text += llvm::formatv("typedef {0} {1};\n",
                          GetUnboxedTypeAsString(llvm_compat::CanonicalTagType(
                              names_.context(), &decl)),
                          name)
                .str();
  return text + llvm::formatv(
                    "C2TC_DECLARE_RECORD_BYTE_REPR_NAMED({0}, {1})\n#endif\n",
                    name, RecordReprName(decl))
                    .str();
}

uint64_t Emitter::FieldOffset(const clang::FieldDecl &field) const {
  auto &ctx = names_.context();
  return ctx.getASTRecordLayout(field.getParent())
             .getFieldOffset(field.getFieldIndex()) /
         ctx.getCharWidth();
}

uint64_t Emitter::FieldOffset(const AccessInfo &access) const {
  uint64_t offset = 0;
  for (const auto &step : access.projection)
    offset += FieldOffset(*std::get<const clang::FieldDecl *>(step));
  return offset;
}

// An inline flexible member holds the whole elements that fit in the record's
// padding.
clang::QualType
Emitter::GetFixedFieldType(const clang::FieldDecl &field) const {
  auto type = field.getType();
  auto &ctx = names_.context();
  auto *array = ctx.getAsIncompleteArrayType(type);
  if (!array)
    return type;
  auto element = array->getElementType();
  auto available =
      ctx.getASTRecordLayout(field.getParent()).getSize().getQuantity() -
      FieldOffset(field);
  auto width = ctx.getTypeSizeInChars(element).getQuantity();
  return ctx.getConstantArrayType(
      element, llvm::APInt(64, width ? available / width : 0), nullptr,
#if LLVM_VERSION_MAJOR == 15
      clang::ArrayType::Normal, 0);
#else
      clang::ArraySizeModifier::Normal, 0);
#endif
}

std::string Emitter::NativeRecordLayout(const clang::RecordDecl &record) {
  support_.RequireHeader("rc.th");
  support_.RequireHeader("libc2tc_macros.th");
  auto &ctx = names_.context();
  auto name = LayoutType(record);
  auto fields =
      names_.Helper(name + "_layout_fields",
                    "native-fields:" + names_.GetID(record.getCanonicalDecl()));
  auto text = llvm::formatv("\ntypedef {0} {1};\n#define {2}(F, C)",
                            GetUnboxedTypeAsString(
                                llvm_compat::CanonicalTagType(ctx, &record)),
                            name, fields)
                  .str();
  auto append = [&](auto &&self, const clang::RecordDecl &parent,
                    uint64_t base) -> void {
    for (auto *field : parent.fields()) {
      auto offset = base + FieldOffset(*field);
      if (field->isAnonymousStructOrUnion()) {
        self(self, *field->getType()->getAsRecordDecl(), offset);
        continue;
      }
      if (field->isBitField() || field->getType().isVolatileQualified() ||
          field->getType()->isAtomicType())
        continue;
      auto type = field->getType();
      auto kind = type->isArrayType()    ? "CArray"
                  : type->isRecordType() ? "Record"
                                         : "Value";
      text += llvm::formatv(" F(C, {0}, ({1}), {2}, {3}, {4})", kind,
                            type->isArrayType() ? ArrayElementType(type)
                                                : GetUnboxedTypeAsString(type),
                            Name(field), offset,
                            ctx.getTypeSizeInChars(type).getQuantity())
                  .str();
    }
  };
  append(append, record, 0);
  return text +
         llvm::formatv("\nC2TC_DEFINE_NATIVE_RECORD({0}, {1}, {2})\n", name,
                       ctx.getASTRecordLayout(&record).getSize().getQuantity(),
                       fields)
             .str();
}

llvm::Expected<std::string>
Emitter::ConvertFieldInit(clang::QualType type, const clang::Expr *init,
                          llvm::ArrayRef<SourceEdit> edits,
                          bool native_storage) {
  if (type->isArrayType() && !IsVaCursorType(names_.context(), type)) {
    if (native_storage)
      return NativeArrayInitializer(type, init, edits);
    return EmitFixedArrayInitializer(type, init, edits);
  }
  auto name = GetUnboxedTypeAsString(type);
  if (!init || clang::isa<clang::ImplicitValueInitExpr>(init))
    return GetDefaultAsString(type, name);
  auto value = Operand(init, edits);
  if (!value)
    return value.takeError();
  if (type->isRecordType() && !type->isUnionType() &&
      clang::isa<clang::InitListExpr>(init)) {
    if (!value->starts_with('{')) {
      const auto *list = clang::cast<clang::InitListExpr>(init);
      std::string members;
      for (auto *field : type->getAsRecordDecl()->getDefinition()->fields()) {
        const auto index = field->getFieldIndex();
        const auto *member =
            index < list->getNumInits() ? list->getInit(index) : nullptr;
        auto item = ConvertFieldInit(field->getType(), member, edits,
                                     !OwnedRecord(type));
        if (!item)
          return item.takeError();
        members += llvm::formatv(".{0} = {1}, ", Name(field), *item).str();
      }
      return "((" + name + "){" + members + "})";
    }
    return "((" + name + ")" + *value + ")";
  }
  return value;
}

llvm::Expected<std::string> Emitter::Render(const RecordFields &group,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  std::string text;
  for (auto *field : group.declarations) {
    if (!text.empty())
      text += "; ";
    auto type = field->getType();
    auto name = Name(field);
    if (auto *array = names_.context().getAsConstantArrayType(type))
      text += llvm::formatv("{0} {1}[{2}]",
                            GetUnboxedTypeAsString(array->getElementType()),
                            name, array->getSize().getLimitedValue())
                  .str();
    else
      text +=
          llvm::formatv("{0}{1} {2}", type.isConstQualified() ? "const " : "",
                        GetUnboxedTypeAsString(type), name)
              .str();
  }
  return text;
}
} // namespace cpp2rust::converter2::emit
