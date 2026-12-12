#include <clang/AST/FormatString.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecordLayout.h>
#include <clang/Basic/Builtins.h>
#include <llvm/Support/FormatVariadic.h>

#include "converter2/ast_helpers.h"
#include "converter2/emit/emitter.h"
#include "converter2/rules/registry.h"
#include "protocols/emit.h"
#include "rule_call.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2::emit {
namespace {
class PrintfAddressArgs
    : public clang::analyze_format_string::FormatStringHandler {
public:
  bool HandlePrintfSpecifier(const clang::analyze_printf::PrintfSpecifier &spec,
                             const char *, unsigned,
                             const clang::TargetInfo &) override {
    if (spec.consumesDataArgument()) {
      using Conversion = clang::analyze_format_string::ConversionSpecifier;
      if (spec.getConversionSpecifier().getKind() == Conversion::pArg)
        addresses_.insert(spec.getArgIndex());
      else
        other_uses_.insert(spec.getArgIndex());
    }
    for (const auto &amount : {spec.getFieldWidth(), spec.getPrecision()})
      if (amount.getHowSpecified() ==
          clang::analyze_format_string::OptionalAmount::Arg)
        other_uses_.insert(amount.getArgIndex());
    return true;
  }

  bool HandleInvalidPrintfConversionSpecifier(
      const clang::analyze_printf::PrintfSpecifier &, const char *,
      unsigned) override {
    valid_ = false;
    return false;
  }

  bool IsAddress(unsigned index) const {
    return valid_ && addresses_.contains(index) && !other_uses_.contains(index);
  }

private:
  llvm::DenseSet<unsigned> addresses_;
  llvm::DenseSet<unsigned> other_uses_;
  bool valid_ = true;
};
} // namespace

std::string Emitter::ReadValue(const std::string &type,
                               const std::string &value) {
  return llvm::formatv("c2tc_value_read<{0}>(&_Const ({1}))", type, value)
      .str();
}

std::string Emitter::WriteValue(const std::string &type,
                                const std::string &target,
                                const std::string &value) {
  return llvm::formatv("c2tc_value_write<{0}>(&_Const ({1}), {2})", type,
                       target, value)
      .str();
}

std::string Emitter::BoxValue(clang::QualType source_type,
                              const std::string &type,
                              const std::string &value) {
  support_.RequireHeader("rc.th");
  if (RequiresBorrowedFunctionCopy(source_type))
    return llvm::formatv(
               "({{ {0} __c2tc_pointer = {1}; Value<{0}> __c2tc_owner = "
               "c2tc_value_from_pointer<{0}>(&_Const __c2tc_pointer); "
               "__c2tc_owner; "
               "})",
               type, value)
        .str();
  return llvm::formatv("Rc<RefCell<{0}>>::new(RefCell<{0}>::new({1}))", type,
                       value)
      .str();
}

std::string Emitter::ConvertScalarCast(std::string value, clang::QualType to,
                                       clang::QualType from) {
  if (from->isRealFloatingType()) {
    if (to->isBooleanType())
      return llvm::formatv("(({0}) != 0.0)", value).str();
    auto *tag = to->getAs<clang::EnumType>();
    if (to->isIntegerType() || tag) {
      support_.RequireHeader("cast.th");
      auto integer = tag ? tag->getDecl()->getIntegerType() : to;
      auto cast = llvm::formatv("c2tc_float_to_int<{0}, {1}>({2})",
                                GetUnboxedTypeAsString(integer),
                                GetUnboxedTypeAsString(from), value)
                      .str();
      return tag ? llvm::formatv("(({0})({1}))", GetUnboxedTypeAsString(to),
                                 cast)
                       .str()
                 : cast;
    }
  }
  return llvm::formatv("(({0})({1}))", GetUnboxedTypeAsString(to), value).str();
}

std::string
Emitter::LiteralName(const clang::CompoundLiteralExpr *literal) const {
  return names_.Helper(
      "compound",
      "compound:" + std::to_string(literal->getBeginLoc().getRawEncoding()));
}

llvm::Expected<std::string> Emitter::Render(DiscardValue discard,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  if (!discard.evaluate)
    return std::string("(void)0");
  auto value = Operand(discard.expression, edits);
  if (!value)
    return value.takeError();
  return llvm::formatv("c2tc_discard<{0}>({1})",
                       GetUnboxedTypeAsString(discard.expression->getType()),
                       *value)
      .str();
}

llvm::Expected<std::string> Emitter::Render(const AssignmentSequence &sequence,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  std::string body;
  for (const auto *operation : sequence.operations) {
    auto statement = Operand(operation, edits);
    if (!statement)
      return statement.takeError();
    body += *statement + " ";
  }
  return ScopedResult("{ " + body + " }", "", names_.context().VoidTy, false);
}

llvm::Expected<std::string> Emitter::Render(ByteCopyLoop copy,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto target = Operand(copy.target, edits);
  if (!target)
    return target.takeError();
  auto source = Operand(copy.source, edits);
  if (!source)
    return source.takeError();
  auto length = Operand(copy.length, edits);
  if (!length)
    return length.takeError();
  support_.RequireHeader("cstr.th");
  // The byte transaction consumes both arguments. Preserve named
  // pointer slots that the original loop only borrowed.
  auto retain_local = [&](const clang::Expr *expr, std::string value) {
    const auto *ref =
        clang::dyn_cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
    if (ref && ref->getType()->isPointerType() && value == Name(ref->getDecl()))
      return CopyPointer(std::move(value), ref->getType(),
                         AccessReceiver::Local);
    return value;
  };
  return llvm::formatv("{{ c2tc_copy_object_bytes_forward({0}, {1}, {2}); }",
                       retain_local(copy.target, std::move(*target)),
                       retain_local(copy.source, std::move(*source)), *length)
      .str();
}

llvm::Expected<std::string> Emitter::Render(PointerTest test,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto left = Operand(test.left, edits);
  if (!left)
    return left.takeError();
  auto source_type = test.left->getType();
  auto type = GetUnboxedTypeAsString(source_type);
  std::string comparison;
  if (test.field_is_null) {
    comparison = std::move(*left);
  } else if (!test.right && test.left->getType()->isFunctionPointerType()) {
    comparison = "((" + *left + ") == nullptr)";
  } else if (!test.right) {
    comparison = test.left_receiver == AccessReceiver::Local
                     ? llvm::formatv("({0}).is_null()", *left).str()
                     : llvm::formatv("c2tc_ptr_is_null_owned<{0}>({1})", type,
                                     CopyPointer(std::move(*left), source_type,
                                                 test.left_receiver))
                           .str();
  } else {
    auto right = Operand(test.right, edits);
    if (!right)
      return right.takeError();
    const bool local = test.left_receiver == AccessReceiver::Local &&
                       test.right_receiver == AccessReceiver::Local;
    if (local) {
      comparison =
          llvm::formatv("({0}).eq(&_Const ({1}))", *left, *right).str();
    } else {
      auto a = CopyPointer(std::move(*left), source_type, test.left_receiver);
      auto b = CopyPointer(std::move(*right), source_type, test.right_receiver);
      comparison =
          llvm::formatv("c2tc_ptr_eq_owned<{0}>({1}, {2})", type, a, b).str();
    }
  }
  return test.negate ? "(!(" + comparison + "))" : comparison;
}

std::string Emitter::CopyPointer(std::string value, const std::string &type,
                                 AccessReceiver receiver) {
  switch (receiver) {
  case AccessReceiver::Local:
    return llvm::formatv("({0}).clone()", value).str();
  case AccessReceiver::Slot:
    return llvm::formatv("c2tc_value_read<{0}>(&_Const ({1}))", type, value)
        .str();
  case AccessReceiver::StaticSlot:
    return llvm::formatv("c2tc_value_read_owned<{0}>({1})", type, value).str();
  case AccessReceiver::Temporary:
    return value;
  }
  llvm_unreachable("[C2TC-INTERNAL] unknown pointer receiver");
}

std::string Emitter::CopyPointer(std::string value, clang::QualType type,
                                 AccessReceiver receiver) {
  if (receiver == AccessReceiver::Slot)
    return ReadValue(GetUnboxedTypeAsString(type), value);
  return CopyPointer(std::move(value), GetUnboxedTypeAsString(type), receiver);
}

// Corresponds to ConverterRefCount::ConvertBinaryOperator; the runtime owns
// the comparison, difference and offset of checked pointers.
llvm::Expected<std::string> Emitter::Render(PointerMath math,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  const auto *lhs = math.operation->getLHS();
  const auto *rhs = math.operation->getRHS();
  auto left = Operand(lhs, edits);
  if (!left)
    return left.takeError();
  auto right = Operand(rhs, edits);
  if (!right)
    return right.takeError();
  support_.RequireHeader("rc.th");
  const bool subtract = math.operation->getOpcode() == clang::BO_Sub;
  if (lhs->getType()->isPointerType() && rhs->getType()->isPointerType()) {
    const auto type = GetUnboxedTypeAsString(lhs->getType());
    if (math.left == AccessReceiver::Local &&
        math.right == AccessReceiver::Local) {
      if (subtract)
        return llvm::formatv("({0}).difference(&_Const ({1}))", *left, *right)
            .str();
      return llvm::formatv("((int)({0}).partial_cmp(&_Const ({1})) {2} 0)",
                           *left, *right, math.operation->getOpcodeStr().str())
          .str();
    }
    auto a = CopyPointer(std::move(*left), lhs->getType(), math.left);
    auto b = CopyPointer(std::move(*right), lhs->getType(), math.right);
    if (subtract) {
      auto element_type = lhs->getType()->getPointeeType();
      return llvm::formatv("c2tc_ptr_difference_owned<{0}>({1}, {2})",
                           GetUnboxedTypeAsString(element_type), a, b)
          .str();
    }
    return llvm::formatv("(c2tc_ptr_partial_cmp_owned<{0}>({1}, {2}) {3} 0)",
                         type, a, b, math.operation->getOpcodeStr().str())
        .str();
  }
  const bool first = lhs->getType()->isPointerType();
  const auto *base = first ? lhs : rhs;
  const auto *amount = first ? rhs : lhs;
  auto &pointer = first ? *left : *right;
  auto &step = first ? *right : *left;
  auto receiver = first ? math.left : math.right;
  auto delta =
      PointerOffset(*amount, std::move(step), subtract, math.check_step);
  if (receiver == AccessReceiver::Local)
    return llvm::formatv("({0}).offset_by({1})", pointer, delta).str();
  auto value = CopyPointer(std::move(pointer), base->getType(), receiver);
  if (base->getType()->isVoidPointerType()) {
    support_.RequireHeader("void.th");
    return llvm::formatv("c2tc_any_offset_by_owned({0}, {1})", value, delta)
        .str();
  }
  return OffsetPointer(
      value, GetUnboxedTypeAsString(base->getType()->getPointeeType()), delta);
}

llvm::Expected<std::string> Emitter::Render(ConversionInfo conversion,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto *cast = conversion.operation;
  if (conversion.fgets_reader) {
    support_.RequireHeader("stdio/stdio.th");
    return std::string("refcount_fgets_reader");
  }
  const auto from = cast->getSubExpr()->getType();
  const auto to = cast->getType();
  const bool erase_function =
      from->isFunctionPointerType() && to->isVoidPointerType();
  const bool restore_function =
      from->isVoidPointerType() && to->isFunctionPointerType();
  if (cast->getCastKind() == clang::CK_BitCast &&
      (erase_function || restore_function) &&
      !cast->getSubExpr()->isNullPointerConstant(
          names_.context(), clang::Expr::NPC_ValueDependentIsNotNull)) {
    auto operand = Operand(cast->getSubExpr(), edits);
    if (!operand)
      return operand.takeError();
    support_.RequireHeader("void.th");
    return llvm::formatv("{0}({1}, {2})",
                         erase_function ? "C2TC_FUNCTION_TO_ANY"
                                        : "C2TC_FUNCTION_FROM_ANY",
                         GetUnboxedTypeAsString(erase_function ? from : to),
                         *operand)
        .str();
  }
  if (cast->getCastKind() == clang::CK_NullToPointer ||
      (cast->getCastKind() == clang::CK_BitCast &&
       (cast->getType()->isFunctionPointerType() ||
        rules_.IsNativePointer(cast->getType()))))
    return GetDefaultAsString(cast->getType(),
                              GetUnboxedTypeAsString(cast->getType()));
  auto *operand = cast->getSubExpr();
  auto value = conversion.receiver == AccessReceiver::StaticSlot
                   ? llvm::Expected<std::string>(StaticOwner(operand))
                   : Operand(operand, edits);
  if (!value)
    return value.takeError();
  if (cast->getCastKind() == clang::CK_PointerToIntegral ||
      cast->getCastKind() == clang::CK_IntegralToPointer) {
    support_.RequireHeader("void.th");
    auto &ctx = names_.context();
    if (cast->getCastKind() == clang::CK_PointerToIntegral) {
      if (operand->getType()->isFunctionPointerType())
        return ConvertScalarCast(
            llvm::formatv(
                "c2tc_pointer_to_integer(C2TC_FUNCTION_TO_ANY({0}, {1}))",
                GetUnboxedTypeAsString(operand->getType()), *value)
                .str(),
            cast->getType(), ctx.getSizeType());
      auto source =
          BuildPointerCastCall(operand->getType(), ctx.VoidPtrTy,
                               conversion.receiver, std::move(*value));
      return ConvertScalarCast("c2tc_pointer_to_integer(" + source + ")",
                               cast->getType(), ctx.getSizeType());
    }
    auto integer = ConvertScalarCast(std::move(*value), ctx.getSizeType(),
                                     operand->getType());
    return BuildPointerCastCall(ctx.VoidPtrTy, cast->getType(),
                                AccessReceiver::Temporary,
                                "AnyPtr::from_int(" + integer + ")");
  }
  if (cast->getType()->isPointerType()) {
    if (cast->getCastKind() == clang::CK_BitCast)
      return BuildPointerCastCall(operand->getType(), cast->getType(),
                                  conversion.receiver, std::move(*value));
    return value;
  }
  return ConvertScalarCast(std::move(*value), cast->getType(),
                           cast->getSubExpr()->getType());
}

// Reuse the ordinary pointer conversion for a view's read/write callbacks.
// A canonical type pair has one helper, independent of the expression site.
std::string Emitter::PointerValueConversion(clang::QualType from,
                                            clang::QualType to) {
  const bool erased_source = from->isVoidPointerType();
  const bool erased_target = to->isVoidPointerType();
  if (erased_source || erased_target) {
    support_.RequireHeader("void.th");
    if (erased_source && erased_target)
      return "c2tc_any_identity";
    auto pointer = erased_source ? to : from;
    auto element = pointer->getPointeeType();
    if (!pointer->isFunctionPointerType() && !IsPointerSlotValue(element) &&
        !HasAggregateByteRepr(element)) {
      if (erased_source)
        return llvm::formatv("c2tc_ptr_from_any_default_owned<{0}>",
                             ConvertPointeeType(pointer))
            .str();
      return llvm::formatv("c2tc_ptr_to_any_default_owned<{0}>",
                           GetUnboxedTypeAsString(pointer))
          .str();
    }
  }
  auto key = std::make_pair(from.getCanonicalType(), to.getCanonicalType());
  auto [found, inserted] = pointer_casts_.try_emplace(
      key, names_.Helper(
               "cast_" + names_.TypeStem(from) + "_to_" + names_.TypeStem(to),
               "pointer-cast:" + from.getCanonicalType().getAsString() + ':' +
                   to.getCanonicalType().getAsString()));
  const std::string name = found->second;
  if (inserted) {
    auto body = BuildPointerCastCall(from, to, AccessReceiver::Temporary,
                                     "__c2tc_source");
    pending_pointer_casts_ += support_.DefineOnce(
        name, llvm::formatv(
                  "static _Safe {0} {1}({2} __c2tc_source) {{ return {3}; }\n",
                  GetUnboxedTypeAsString(to), name,
                  GetUnboxedTypeAsString(from), body)
                  .str());
  }
  return name;
}

std::string Emitter::FormatAnyCast(bool erase, std::string_view element,
                                   std::string_view pointer,
                                   std::string_view repr, bool borrowed) {
  return llvm::formatv(
             "{0}<{1}>({2}, {3})",
             erase
                 ? (borrowed ? "c2tc_ptr_to_any" : "c2tc_ptr_to_any_owned")
                 : (borrowed ? "c2tc_ptr_from_any" : "c2tc_ptr_from_any_owned"),
             element, pointer, repr.empty() ? "nullptr" : repr)
      .str();
}

// Emit the layout provider in the translation unit that owns the record.
std::string Emitter::PrivatePointerCast(clang::QualType pointee,
                                        std::string element,
                                        const std::filesystem::path &owner,
                                        bool erase, std::string value) {
  ForwardSignatureType(pointee);
  const auto name = RecordReprName(*pointee->getAsRecordDecl()) +
                    (erase ? "_erase_pointer" : "_restore_pointer");
  const auto typed = "Ptr<" + element + ">";
  const auto &input = erase ? typed : std::string("AnyPtr");
  const auto &output = erase ? std::string("AnyPtr") : typed;
  const bool has_repr = HasAggregateByteRepr(pointee);
  auto setup = has_repr ? llvm::formatv("C2TCByteRepr<{0}> repr = {1}; ",
                                        element, ByteRepr(pointee))
                              .str()
                        : std::string();
  auto operation =
      FormatAnyCast(erase, element, "pointer", has_repr ? "&_Const repr" : "");
  const auto signature =
      llvm::formatv("_Safe {0} {1}({2} pointer)", output, name, input).str();
  auto declaration = signature + ";\n";
  support_.AddPrivateReprDeclaration(declaration);
  private_reprs_->providers[owner].try_emplace(
      name, PrivatePointerReprs::Provider{
                std::move(declaration),
                llvm::formatv("{0} {{ {1}{2} result = {3}; return result; }\n",
                              signature, setup, output, operation)
                    .str()});
  return name + '(' + value + ')';
}

std::string Emitter::BuildPointerCastCall(clang::QualType from,
                                          clang::QualType to,
                                          AccessReceiver receiver,
                                          std::string value) {
  const bool erased_source = from->isVoidPointerType();
  const bool erased_target = to->isVoidPointerType();
  const bool local = receiver == AccessReceiver::Local;
  const auto borrowed = "&_Const (" + value + ")";
  auto repr_for = [&](clang::QualType type) {
    return HasAggregateByteRepr(type) ? ByteRepr(type) : std::string();
  };
  auto from_type = from->getPointeeType();
  auto to_type = to->getPointeeType();
  if (erased_source || erased_target)
    support_.RequireHeader("void.th");
  if (private_reprs_) {
    auto from_owner = PrivatePointeeOwner(from_type);
    auto to_owner = PrivatePointeeOwner(to_type);
    if (!erased_source && !erased_target && (from_owner || to_owner)) {
      const auto any = names_.context().VoidPtrTy;
      auto erased = BuildPointerCastCall(from, any, receiver, std::move(value));
      return BuildPointerCastCall(any, to, AccessReceiver::Temporary,
                                  std::move(erased));
    }
    if (erased_target && from_owner)
      return PrivatePointerCast(from_type, ConvertPointeeType(from),
                                *from_owner, true,
                                CopyPointer(std::move(value), from, receiver));
    if (erased_source && to_owner)
      return PrivatePointerCast(
          to_type, ConvertPointeeType(to), *to_owner, false,
          CopyPointer(std::move(value), "AnyPtr", receiver));
  }
  if (erased_source && erased_target)
    return CopyPointer(std::move(value), "AnyPtr", receiver);
  auto source_repr = repr_for(from_type);
  auto target_repr = repr_for(to_type);
  if ((erased_source && IsPointerSlotValue(to_type)) ||
      (erased_target && IsPointerSlotValue(from_type))) {
    auto slot = erased_source ? to_type : from_type;
    auto erased = names_.context().VoidPtrTy;
    auto read = PointerValueConversion(erased_source ? erased : slot,
                                       erased_source ? slot : erased);
    auto write = PointerValueConversion(erased_source ? slot : erased,
                                        erased_source ? erased : slot);
    auto function = erased_source
                        ? (local ? "c2tc_ptr_from_any_with_slots"
                                 : "c2tc_ptr_from_any_with_slots_owned")
                        : (local ? "c2tc_ptr_to_any_with_slots"
                                 : "c2tc_ptr_to_any_with_slots_owned");
    auto repr = erased_source ? target_repr : source_repr;
    return llvm::formatv(
               "{0}<{1}>({2}, {3}, {4}, {5})", function,
               ConvertPointeeType(erased_source ? to : from),
               local ? borrowed
                     : CopyPointer(std::move(value),
                                   GetUnboxedTypeAsString(from), receiver),
               read, write, repr.empty() ? "nullptr" : BorrowByteRepr(repr))
        .str();
  }
  if (erased_source && receiver == AccessReceiver::Slot && target_repr.empty())
    return llvm::formatv("c2tc_ptr_from_any_slot<{0}>({1})",
                         ConvertPointeeType(to), borrowed)
        .str();
  if (erased_source || erased_target) {
    const auto &repr = erased_target ? source_repr : target_repr;
    return FormatAnyCast(
        erased_target, ConvertPointeeType(erased_target ? from : to),
        local ? borrowed
              : CopyPointer(std::move(value), GetUnboxedTypeAsString(from),
                            receiver),
        repr.empty() ? std::string() : BorrowByteRepr(repr), local);
  }
  auto target = ConvertPointeeType(to);
  support_.RequireHeader("rc.th");
  if (from_type->isPointerType() && to_type->isPointerType()) {
    const auto read = PointerValueConversion(from_type, to_type);
    const auto write = PointerValueConversion(to_type, from_type);
    return llvm::formatv(
               "c2tc_value_view_cast{0}<{1}, {2}>({3}, {4}, {5})",
               local ? "" : "_owned", ConvertPointeeType(from), target,
               local ? borrowed
                     : CopyPointer(std::move(value),
                                   GetUnboxedTypeAsString(from), receiver),
               read, write)
        .str();
  }
  auto pointer = local ? borrowed : CopyPointer(std::move(value), from, receiver);
  auto ownership = local ? "" : "_owned";
  auto source_element = ConvertPointeeType(from);
  if (source_repr.empty() && target_repr.empty())
    return llvm::formatv("c2tc_reinterpret_cast{0}<{1}, {2}>({3})", ownership,
                         source_element, target, pointer)
        .str();
  return llvm::formatv(
             "c2tc_reinterpret_cast_with_repr{0}<{1}, {2}>({3}, {4}, {5})",
             ownership, source_element, target, pointer,
             source_repr.empty() ? "nullptr" : BorrowByteRepr(source_repr),
             target_repr.empty() ? "nullptr" : BorrowByteRepr(target_repr))
      .str();
}

llvm::Expected<std::string> Emitter::Render(const BoundaryUse *call,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  return protocols::WrapperName(*call->function);
}

std::string Emitter::ConvertVariadicArg(clang::QualType type,
                                        std::string value) {
  auto name = GetUnboxedTypeAsString(type);
  if (type->isFunctionPointerType())
    return llvm::formatv("C2TC_VA_FROM_FUNCTION(({0}))", value).str();
  if (type->isPointerType() && rules_.IsNativePointer(type))
    return llvm::formatv("c2tc_va_from_raw<{0}>({1})", name, value).str();
  if (type->isVoidPointerType())
    return "VaArg::from_any(" + value + ")";
  if (type->isPointerType())
    return llvm::formatv(
               "VaArg::from_any({0}({1}))",
               PointerValueConversion(type, names_.context().VoidPtrTy), value)
        .str();
  if (type->isRecordType())
    return "(" + value + ").to_va_arg()";
  return llvm::formatv("c2tc_va_from_{0}<{1}>({2})",
                       type->isRealFloatingType() ? "float" : "integer", name,
                       value)
      .str();
}

// Clang's AST already includes the default argument promotions.
llvm::Expected<std::string>
Emitter::EmitVariadicPack(llvm::ArrayRef<const clang::Expr *> args,
                          llvm::ArrayRef<SourceEdit> edits) {
  support_.RequireHeader("va_args.th");
  support_.RequireHeader("libc2tc_macros.th");
  auto pack =
      llvm::formatv("C2TC_FIXED_ARRAY_BUILD((VaArg), with_capacity({0}), ",
                    args.size())
          .str();
  for (auto *arg : args) {
    auto value = Operand(arg, edits);
    if (!value)
      return value.takeError();
    pack += llvm::formatv("C2TC_FIXED_ARRAY_PUSH({0}); ",
                          ConvertVariadicArg(arg->getType(), std::move(*value)))
                .str();
  }
  return pack + ')';
}

std::string Emitter::BindIndirectCallee(clang::QualType type,
                                        std::string_view value) {
  support_.RequireHeader("rc.th");
  return llvm::formatv("{0} __c2tc_callee = {1}; "
                       "if (__c2tc_callee == nullptr) "
                       "{2}(\"Cannot call a null function pointer.\"); ",
                       GetUnboxedTypeAsString(type), value, "c2tc_fail")
      .str();
}

llvm::Expected<std::string> Emitter::Render(FunctionCall call,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto callee = Operand(call.callee, edits);
  if (!callee)
    return callee.takeError();
  auto expression =
      call.indirect ? std::string("__c2tc_callee(") : *callee + '(';
  const auto args =
      llvm::ArrayRef(call.operation->getArgs(), call.operation->getNumArgs());
  const auto fixed = call.fixed_count.value_or(args.size());
  for (auto *arg : args.take_front(fixed)) {
    auto value = Operand(arg, edits);
    if (!value)
      return value.takeError();
    if (arg != call.operation->getArg(0))
      expression += ", ";
    expression += std::move(*value);
  }
  if (call.fixed_count) {
    auto pack = EmitVariadicPack(args.drop_front(fixed), edits);
    if (!pack)
      return pack.takeError();
    if (fixed)
      expression += ", ";
    expression += *pack;
  }
  expression += ')';
  if (!call.indirect)
    return expression;
  auto source_type = call.operation->getType();
  auto type = GetUnboxedTypeAsString(source_type);
  auto setup = BindIndirectCallee(call.callee->getType(), std::move(*callee));
  // The callee is a native pointer and the arguments move into the call.
  // A named result can leave this expression directly.
  if (call.result_used && !source_type->isVoidType())
    return llvm::formatv(
               "({{ {0}{1} __c2tc_call_result = {2}; __c2tc_call_result; })",
               setup, type, expression)
        .str();
  expression = CaptureResult(source_type, type, false, std::move(expression));
  return "({ " + setup + expression + "; (void)0; })";
}

std::string Emitter::ReadVariadicArgument(clang::QualType type,
                                          const std::string &name,
                                          const std::string &cursor,
                                          bool managed) {
  auto take = managed ? "c2tc_va_arg_in_value" : "c2tc_va_arg";
  std::string reader;
  const bool function = type->isFunctionPointerType();
  if (function)
    reader = "c2tc_va_get_function_value";
  else if (rules_.IsNativePointer(type))
    reader = "c2tc_va_get_raw<" + name + ">";
  else if (type->isVoidPointerType())
    reader = "c2tc_va_get_any";
  else if (type->isPointerType())
    return llvm::formatv(
               "{0}({1}<AnyPtr>({2}, c2tc_va_get_any))",
               PointerValueConversion(names_.context().VoidPtrTy, type),
               take, cursor)
        .str();
  else if (auto *record = type->getAsRecordDecl())
    reader = LayoutType(*record) + "::get_va_arg";
  else
    reader =
        llvm::formatv("c2tc_va_get_{0}<{1}>",
                      type->isRealFloatingType() ? "float" : "integer", name)
            .str();
  const auto function_value = "C2TCByteValue";
  auto read =
      llvm::formatv("{0}<{1}>({2}, {3})", take,
                    function ? function_value : name, cursor, reader)
          .str();
  if (function)
    return llvm::formatv("C2TC_VA_AS_FUNCTION({0}, {1})", name, read).str();
  return read;
}

llvm::Expected<std::string> Emitter::Render(const VaOperation &op,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  support_.RequireHeader("va_args.th");
  auto access = op.cursor;
  auto operands = AccessOperands(access, edits);
  if (!operands)
    return operands.takeError();
  auto &[place, index] = *operands;
  auto field = SelectField(access, edits);
  if (!field)
    return field.takeError();
  const std::string cursor_type = "Ptr<VaArg>";
  if (op.kind != VaOperationKind::Arg) {
    std::string rhs = cursor_type + "::null()";
    if (op.kind == VaOperationKind::Start)
      rhs = "Ptr<VaArg>::from_stack_array(&_Const __c2tc_varargs_owner)";
    else if (op.source) {
      auto value = Operand(op.source, edits);
      if (!value)
        return value.takeError();
      rhs = std::move(*value);
    }
    access.result_used = false;
    return Write(access, place, std::move(rhs), cursor_type, true, index,
                 *field);
  }
  const auto type = access.operation->getType();
  auto name = GetUnboxedTypeAsString(type);
  if (access.projection.empty() && (access.path == AccessPath::Direct ||
                                    access.path == AccessPath::ManagedObject))
    return ReadVariadicArgument(
        type, name,
        (access.path == AccessPath::Direct ? "&_Mut (" : "&_Const (") + place +
            ")",
        access.path == AccessPath::ManagedObject);
  auto read = ReadVariadicArgument(type, name, "__c2tc_slot", false);
  auto body = WithPositionMutation(
      access, place, cursor_type, index, *field,
      CaptureResult(type, name, access.result_used, std::move(read)) + ";");
  return ScopedResult("{ " + body + " }", name, type, access.result_used);
}

llvm::Expected<std::string> Emitter::Render(FunctionValue value,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  if (!value.wrapper.empty()) {
    support_.RequireHeader(
        value.wrapper == "c2tc_native_fprintf" ? "stdio/shim.th" : "io.th");
    return value.wrapper.str();
  }
  auto pointer = Operand(value.pointer, edits);
  if (!pointer)
    return pointer.takeError();
  return "(" + *pointer + ")";
}

// Reuses the native format boundary and checked string borrow used by
// ConverterRefCount::ConvertNativePrintf. Evaluate arguments before
// taking any of their native borrows.
llvm::Expected<std::string> Emitter::Render(FormatCall call,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  std::string setup;
  auto callee = call.format.wrapper.str();
  if (call.format.managed_cursor) {
    support_.RequireHeader("io.th");
    std::string arguments;
    for (const auto *arg : call.operation->arguments()) {
      auto operand = Operand(arg, edits);
      if (!operand)
        return operand.takeError();
      if (!arguments.empty())
        arguments += ", ";
      arguments += std::move(*operand);
    }
    return callee + '(' + arguments + ')';
  }
  if (call.callee) {
    auto value = Operand(call.callee, edits);
    if (!value)
      return value.takeError();
    callee = "__c2tc_callee";
    setup = BindIndirectCallee(call.callee->getType(), *value);
  } else {
    support_.RequireHeader(callee == "safe_printf" ? "print.th"
                                                   : "stdio/stdio.th");
  }
  std::string guards;
  std::string args;
  PrintfAddressArgs format_addresses;
  const auto format_index = call.format.format_index;
  bool known_format = false;
  if (const auto *format = clang::dyn_cast<clang::StringLiteral>(
          call.operation->getArg(format_index)->IgnoreParenImpCasts());
      format && format->getCharByteWidth() == 1) {
    const auto bytes = format->getBytes().split('\0').first;
    const auto &ctx = names_.context();
    known_format = !clang::analyze_format_string::ParsePrintfString(
        format_addresses, bytes.begin(), bytes.end(), ctx.getLangOpts(),
        ctx.getTargetInfo(), false);
  }
  const bool materialize = llvm::any_of(
      llvm::drop_begin(call.operation->arguments(), call.format.format_index),
      [](const auto *arg) {
        return arg->getType()->isPointerType() &&
               !clang::isa<clang::StringLiteral>(arg->IgnoreParenImpCasts());
      });
  for (unsigned i = 0; i < call.operation->getNumArgs(); ++i) {
    auto *arg = call.operation->getArg(i);
    auto type = arg->getType();
    auto *literal =
        clang::dyn_cast<clang::StringLiteral>(arg->IgnoreParenImpCasts());
    const bool tail = i >= call.format.format_index;
    std::string value;
    if (tail && literal) {
      auto spelling = source_.Read(
          clang::CharSourceRange::getTokenRange(literal->getSourceRange()));
      if (!spelling)
        return spelling.takeError();
      value = spelling->str();
    } else {
      auto operand = Operand(arg, edits);
      if (!operand)
        return operand.takeError();
      value = std::move(*operand);
      auto name = "__c2tc_format_arg_" + std::to_string(i);
      const bool pointer_address =
          known_format && i > format_index && type->isPointerType() &&
          !type->isFunctionPointerType() &&
          format_addresses.IsAddress(i - format_index - 1);
      if (pointer_address && !type->isVoidPointerType()) {
        const auto target = names_.context().VoidPtrTy;
        value = BuildPointerCastCall(type, target, AccessReceiver::Temporary,
                                     std::move(value));
        type = target;
      }
      const bool address = tail && type->isVoidPointerType();
      const bool string =
          tail && type->isPointerType() && type->getPointeeType()->isCharType();
      if (tail && type->isPointerType() && !string && !address)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "native format argument requires a character or void pointer");
      if (string && !names_.context().hasSameUnqualifiedType(
                        type->getPointeeType(), names_.context().CharTy)) {
        auto target = names_.context().getPointerType(names_.context().CharTy);
        value = BuildPointerCastCall(type, target, AccessReceiver::Temporary,
                                     std::move(value));
        type = target;
      }
      if (materialize)
        setup += llvm::formatv("{0} {1} = {2}; ", GetUnboxedTypeAsString(type),
                               name, value)
                     .str();
      if (string) {
        // The arguments are already evaluated. A null err format exits without
        // borrowing any of its unused variadic arguments.
        if (i == format_index && call.format.null_format_exits)
          guards += llvm::formatv("if ({0}.is_null()) {1}({2}, nullptr); ",
                                  name, callee, args)
                        .str();
        guards +=
            llvm::formatv(
                "StrongPtr<char> {0}_root = {0}.upgrade(); "
                "ByteSliceBorrow<char> {0}_guard = ByteSliceBorrow<char>::new("
                "&_Const {0}_root, 0, 0, 1); ",
                name)
                .str();
        value = name + "_guard.read_data()";
      } else if (address) {
        value = "c2tc_any_pointer_value(&_Const " + name + ")";
      } else if (materialize) {
        value = std::move(name);
      }
    }
    if (i)
      args += ", ";
    args += value;
  }
  auto expression = callee + '(' + args + ')';
  if (setup.empty())
    return expression;
  auto type = call.operation->getType();
  auto name = GetUnboxedTypeAsString(type);
  auto result =
      CaptureResult(type, name, call.result_used, std::move(expression));
  return ScopedResult("{ " + setup + guards + result + "; }", name, type,
                      call.result_used);
}

// 沿用 Converter::WrapRuleBindings，继续调用同一份规则清理生成函数。
std::string
Emitter::WrapRuleBindings(std::string text,
                          const std::vector<rule_call::RuleBinding> &bindings) {
  if (bindings.empty())
    return text;
  support_.RequireHeader("expr.th");
  return rule_call::WrapRuleBindings(text, bindings, "__c2tc_call");
}

// 规则可能以定宽整数返回原 C 的 long 等类型；在表达式边界恢复源类型，
// 让赋值、后续运算和变参使用同一表示。别名是否相同由目标编译器检查。
std::string Emitter::ConvertRuleResult(std::string value, clang::QualType type,
                                       const TranslationRule::ExprRule &rule) {
  if ((type->isRealType() || type->isEnumeralType()) &&
      !rule.return_type.type.empty() &&
      rule.return_type.type != GetUnboxedTypeAsString(type))
    return ConvertScalarCast(std::move(value), type, type);
  return value;
}

llvm::Expected<std::string> Emitter::ConvertIRFragment(
    llvm::ArrayRef<TranslationRule::BodyFragment> fragments,
    llvm::ArrayRef<RuleArgument> arguments, bool bound) {
  using namespace TranslationRule;
  std::string text;
  for (const auto &fragment : fragments) {
    if (auto *literal = std::get_if<TextFragment>(&fragment)) {
      text += literal->text;
    } else if (auto *placeholder =
                   std::get_if<PlaceholderFragment>(&fragment)) {
      if (placeholder->n >= arguments.size())
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "rule refers to a missing argument");
      const auto &arg = arguments[placeholder->n];
      if (bound && OwnsValue(arg.type)) {
        text += llvm::formatv("c2tc_clone<{0}>(&_Const ({1}))",
                              GetUnboxedTypeAsString(arg.type), arg.value)
                    .str();
      } else {
        text += arg.value;
      }
    } else if (std::holds_alternative<VaArgsFragment>(fragment)) {
      text += "__c2tc_va_view";
    } else {
      llvm_unreachable("[C2TC-INTERNAL] unknown rule body fragment");
    }
  }
  return text;
}

llvm::Expected<std::string>
Emitter::RenderArrayBorrow(const MappedExpression &call,
                           llvm::ArrayRef<SourceEdit> edits) {
  const auto &borrow = *call.rule->array_borrow;
  const auto args = call.Arguments();
  std::string setup;
  std::string text = borrow.function + "(";
  for (unsigned i = 0; i < args.size(); ++i) {
    const auto *array = call.array_arguments[i];
    auto value = Operand(array ? array : args[i], edits);
    if (!value)
      return value.takeError();
    if (i)
      text += ", ";
    if (array) {
      const auto qualifier =
          borrow.params[i] == TranslationRule::ArrayArgument::Write ? "&_Mut"
                                                                    : "&_Const";
      text += llvm::formatv("{0} ({1})", qualifier, *value).str();
    } else {
      auto name = "__c2tc_arg_" + std::to_string(i);
      setup += llvm::formatv("{0} {1} = {2}; ",
                             GetUnboxedTypeAsString(args[i]->getType()), name,
                             std::move(*value))
                   .str();
      text += name;
    }
  }
  // Materialize value arguments before the call opens any array borrow.
  text += ')';
  if (call.result_used)
    text = ConvertRuleResult(std::move(text), call.operation->getType(),
                             *call.rule);
  if (setup.empty())
    return text;
  return "({ " + setup + text + "; })";
}

// 实例化已匹配的规则，并安排实参清理。
llvm::Expected<std::string> Emitter::Render(const MappedExpression *call,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  const auto &rule = *call->rule;
  const auto source_args = call->Arguments();
  if (!rule.include.empty())
    support_.RequireHeader(rule.include);
  if (call->function_value)
    return GetRuleFunctionRefName(*call);
  if (!call->array_arguments.empty())
    return RenderArrayBorrow(*call, edits);
  if (!call->borrowed_arguments.empty()) {
    std::string text = rule.borrowed_function + "(";
    for (auto *arg : call->borrowed_arguments) {
      auto value = Operand(arg, edits);
      if (!value)
        return value.takeError();
      text += (text.back() == '(' ? "&_Const (" : ", &_Const (") + *value + ")";
    }
    text += ")";
    if (call->result_used)
      return ConvertRuleResult(std::move(text), call->operation->getType(),
                               rule);
    return text;
  }
  if (auto *arg = call->typed_free_argument) {
    auto value = Operand(arg, edits);
    if (!value)
      return value.takeError();
    auto element = arg->getType()->getPointeeType();
    return llvm::formatv("{0}<{1}>({2})", "c2tc_free_typed",
                         GetUnboxedTypeAsString(element), std::move(*value))
        .str();
  }
  const bool passthrough = rule.is_extern && rule.body.empty();
  auto type = call->operation->getType();
  if (passthrough && (OwnsValue(type) ||
                      std::ranges::any_of(source_args, [&](const auto *arg) {
                        return OwnsValue(arg->getType());
                      })))
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "[C2TC-UNSUPPORTED] native pointer call requires a boundary contract");
  // A real target call already evaluates its arguments once. Inline rules
  // must evaluate all source arguments even when the body ignores some.
  const bool variadic = rule.usesVaArgs();
  const auto count = variadic ? rule.params.size() : source_args.size();
  const bool direct = !variadic && rule.canCallDirectly(count);
  std::vector<rule_call::RuleBinding> bindings;
  std::vector<RuleArgument> arguments;
  if (!passthrough) {
    for (unsigned i = 0; i < count; ++i) {
      auto *arg = source_args[i];
      auto operand = Operand(arg, edits);
      if (!operand)
        return operand.takeError();
      auto value = std::move(*operand);
      auto arg_type = arg->getType();
      if (arg_type->isPointerType() && !arg_type->isFunctionPointerType() &&
          rule.params[i].is_unsafe_pointer)
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "[C2TC-UNSUPPORTED] native pointer "
                                       "argument requires a boundary contract");
      if (!direct) {
        auto name = "__c2tc_arg_" + std::to_string(i);
        bindings.push_back(
            {llvm::formatv("{0} {1} = {2};", GetUnboxedTypeAsString(arg_type),
                           name, value)
                 .str(),
             OwnsValue(arg_type) ? name : std::string()});
        value = std::move(name);
      }
      arguments.push_back({arg_type, std::move(value)});
    }
  }
  if (variadic) {
    auto pack = EmitVariadicPack(source_args.drop_front(count), edits);
    if (!pack)
      return pack.takeError();
    bindings.push_back({"FixedArray<VaArg> __c2tc_va_pack = " + *pack + ";",
                        "__c2tc_va_pack"});
    BindVaView(bindings);
  }
  auto text = passthrough ? Compose(range, edits)
                          : ConvertIRFragment(rule.body, arguments, !direct);
  if (!text)
    return text.takeError();
  if (rule.multi_statement) {
    if (!std::string_view(llvm::StringRef(*text).trim()).ends_with(';'))
      *text += ';';
    *text = "({ " + *text + " })";
  }
  *text = WrapRuleBindings(std::move(*text), bindings);
  if (!passthrough && call->result_used)
    *text = ConvertRuleResult(std::move(*text), type, rule);
  if (rule.is_unsafe_call || passthrough) {
    if (type->isVoidType())
      *text = "({ _Unsafe { " + *text + "; } })";
    else {
      auto name = GetUnboxedTypeAsString(type);
      auto result = CaptureResult(type, name, true, *text) + ";";
      *text = ScopedResult("{ _Unsafe { " + result + " } }", name, type, true);
    }
  }
  if (!call->result_used && OwnsValue(type))
    *text = llvm::formatv("c2tc_discard<{0}>({1})",
                          GetUnboxedTypeAsString(type), *text)
                .str();
  return text;
}

void Emitter::BindVaView(std::vector<rule_call::RuleBinding> &bindings) {
  support_.RequireHeader("va_args.th");
  bindings.push_back(
      {"VaArg __c2tc_empty_va = VaArg::from_int(0);", "__c2tc_empty_va"});
  bindings.push_back({"Slice<VaArg> __c2tc_va_view = "
                      "c2tc_va_pack_slice(&_Const __c2tc_va_pack, "
                      "&_Const __c2tc_empty_va);",
                      {}});
}

llvm::Expected<std::string>
Emitter::Render(const clang::GenericSelectionExpr *expr, clang::CharSourceRange,
                llvm::ArrayRef<SourceEdit> edits) {
  auto selected = Operand(expr->getResultExpr(), edits);
  if (!selected)
    return selected.takeError();
  return "(" + *selected + ")";
}

std::string Emitter::LiteralSpelling(const clang::StringLiteral &literal) {
  std::string text;
  llvm::raw_string_ostream out(text);
  literal.outputString(out);
  return text;
}

std::string Emitter::RenderLiteralPointer(const std::string &literal) {
  support_.RequireHeader("cstr.th");
  return "c2tc_from_literal(&_Const " + literal + ")";
}

llvm::Expected<std::string> Emitter::Render(VariableArraySize size,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto place = Operand(size.operation->getArgumentExpr(), edits);
  if (!place)
    return place.takeError();
  auto &ctx = names_.context();
  const auto *array =
      ctx.getAsVariableArrayType(size.operation->getTypeOfArgument());
  auto length = "(" + *place + ").length()";
  if (size.managed) {
    support_.RequireHeader("libc2tc_macros.th");
    length = "C2TC_READ_VALUE_FIELD((" + *place + "), length())";
  }
  return llvm::formatv(
             "({0} * (size_t){1})", length,
             ctx.getTypeSizeInChars(array->getElementType()).getQuantity())
      .str();
}

llvm::Expected<std::string> Emitter::Render(SourceConstant constant,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit>) {
  const auto *expr = constant.value;
  const clang::StringLiteral *literal = nullptr;
  clang::APValue value;
  if (constant.enumerator) {
    value = clang::APValue(constant.enumerator->getInitVal());
  } else if (auto *predefined = clang::dyn_cast<clang::PredefinedExpr>(expr)) {
    literal = predefined->getFunctionName();
  } else if (auto *location = clang::dyn_cast<clang::SourceLocExpr>(expr)) {
    value = location->EvaluateInContext(names_.context(), nullptr);
    if (value.isLValue())
      literal = clang::dyn_cast_or_null<clang::StringLiteral>(
          value.getLValueBase().get<const clang::Expr *>());
  } else {
    clang::Expr::EvalResult evaluated;
    const auto *call = clang::dyn_cast<clang::CallExpr>(expr);
    const bool constant_query =
        call &&
        call->getBuiltinCallee() == clang::Builtin::BI__builtin_constant_p;
    // Outside constant evaluation Clang may defer a negative answer to
    // LLVM. The converted operand is already erased, so query it here.
    if (expr->EvaluateAsInt(evaluated, names_.context(),
                            clang::Expr::SE_NoSideEffects, constant_query))
      value = std::move(evaluated.Val);
  }
  if (literal) {
    auto text = LiteralSpelling(*literal);
    if (expr->getType()->isPointerType())
      return RenderLiteralPointer(text);
    return text;
  }
  if (!value.isInt())
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "[C2TC-UNSUPPORTED] cannot evaluate source constant at %s",
        expr->getExprLoc()
            .printToString(names_.context().getSourceManager())
            .c_str());
  llvm::SmallString<32> digits;
  value.getInt().toString(digits);
  return llvm::formatv("(({0}){1})", GetUnboxedTypeAsString(expr->getType()),
                       digits.str().str())
      .str();
}

llvm::Expected<std::string> Emitter::Render(const clang::InitListExpr *init,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  if (init->getType()->isScalarType()) {
    if (init->getNumInits())
      return Operand(init->getInit(0), edits);
    return GetDefaultAsString(init->getType(),
                              GetUnboxedTypeAsString(init->getType()));
  }
  const auto *record = init->getType()->getAsRecordDecl();
  if (!record)
    return std::string("{0}");
  if (record->isUnion()) {
    auto name = GetUnboxedTypeAsString(init->getType());
    auto *member = init->getInitializedFieldInUnion();
    if (!member)
      return name + "::default_value()";
    auto type = member->getType();
    auto value = ConvertFieldInit(
        type, init->getNumInits() ? init->getInit(0) : nullptr, edits);
    if (!value)
      return value.takeError();
    auto member_type = GetUnboxedTypeAsString(type);
    auto repr =
        HasAggregateByteRepr(type) ? BorrowByteRepr(ByteRepr(type)) : "nullptr";
    auto cleanup =
        OwnsValue(type)
            ? llvm::formatv("c2tc_discard<{0}>(__c2tc_member); ", member_type)
                  .str()
            : "";
    support_.RequireHeader("reinterpret.th");
    return llvm::formatv(
               "({{ {0} __c2tc_union = {1}::default_value(); "
               "{2} __c2tc_member = {3}; c2tc_byte_repr_encode<{4}>({5}, "
               "&_Const __c2tc_member, "
               "__c2tc_union.__bytes.object_bytes_mut()); "
               "{6}__c2tc_union; })",
               name, name, member_type, *value, member_type, repr, cleanup)
        .str();
  }
  std::string result = "{";
  for (auto *field : record->getDefinition()->fields()) {
    auto index = field->getFieldIndex();
    const auto *member =
        index < init->getNumInits() ? init->getInit(index) : nullptr;
    auto value = ConvertFieldInit(GetFixedFieldType(*field), member, edits,
                                  !OwnedRecord(init->getType()));
    if (!value)
      return value.takeError();
    result += llvm::formatv(" .{0} = {1},", Name(field), *value).str();
  }
  return result + " }";
}

llvm::Expected<std::string>
Emitter::Render(const clang::CompoundLiteralExpr *literal,
                clang::CharSourceRange, llvm::ArrayRef<SourceEdit> edits) {
  auto initial = Operand(literal->getInitializer(), edits);
  if (!initial || literal->getType()->isUnionType())
    return initial;
  return "((" + GetUnboxedTypeAsString(literal->getType()) + ")" + *initial +
         ")";
}

// 容量来自源数组类型。
llvm::Expected<std::string> Emitter::Render(NativeIndex index,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto array = Operand(index.array, edits);
  if (!array)
    return array.takeError();
  auto *expr = index.place->getIdx();
  auto value = Operand(expr, edits);
  if (!value)
    return value.takeError();
  support_.RequireHeader("libc2tc_macros.th");
  support_.RequireHeader("trustc_safety/trustc_safety.th");
  return llvm::formatv("(*C2TC_NATIVE_ARRAY_GET{0}({1}, {2}, (size_t)({3})))",
                       index.write ? "_MUT" : "", *array, index.length, *value)
      .str();
}

llvm::Expected<std::string>
Emitter::CompoundInitialValue(const clang::CompoundLiteralExpr *literal,
                              const std::string &type,
                              llvm::ArrayRef<SourceEdit> edits) {
  if (literal->getType()->isArrayType())
    return EmitFixedArrayInitializer(literal->getType(),
                                     literal->getInitializer(), edits);
  if (literal->getType()->isRecordType())
    return Operand(literal, edits);
  auto *list = clang::cast<clang::InitListExpr>(literal->getInitializer());
  if (list->getNumInits() &&
      !clang::isa<clang::ImplicitValueInitExpr>(list->getInit(0)))
    return Operand(list->getInit(0), edits);
  return llvm::formatv("(({0})0)", type).str();
}

llvm::Expected<std::string>
Emitter::CompoundPointer(const clang::CompoundLiteralExpr *literal,
                         llvm::ArrayRef<SourceEdit> edits, bool decay) {
  auto type = GetUnboxedTypeAsString(literal->getType().getCanonicalType());
  if (literal->isFileScope()) {
    auto initial = CompoundInitialValue(literal, type, edits);
    if (!initial)
      return initial.takeError();
    static_literal_values_.try_emplace(literal, std::move(*initial));
    support_.RequireHeader("static_storage.th");
    if (decay)
      return llvm::formatv("c2tc_ptr_from_stack_array_owned<{0}>({1}())",
                           ArrayElementType(literal->getType()),
                           GlobalGetter(LiteralName(literal)))
          .str();
    return StaticAddress(literal->getType(),
                         GlobalGetter(LiteralName(literal)) + "()");
  }
  support_.RequireHeader("expr.th");
  auto initial = CompoundInitialValue(literal, type, edits);
  if (!initial)
    return initial.takeError();
  auto pointer = llvm::formatv("c2tc_compound_literal<{0}>({1}, &_Mut {2})",
                               type, *initial, LiteralName(literal))
                     .str();
  return decay ? DecayPointer(literal->getType(), pointer) : pointer;
}

std::string Emitter::DecayPointer(clang::QualType type,
                                  const std::string &pointer) {
  support_.RequireHeader("reinterpret.th");
  auto element = names_.context().getAsArrayType(type)->getElementType();
  auto name = GetUnboxedTypeAsString(element);
  auto provider = HasAggregateByteRepr(element)
                      ? GetByteReprProvider(element)
                      : "C2TCScalarByteRepr<" + name + ">";
  return llvm::formatv("c2tc_array_decay_with_repr<{0}, {1}>({2})", name,
                       provider, pointer)
      .str();
}

llvm::Expected<std::pair<std::string, std::string>>
Emitter::AccessOperands(const AccessInfo &access,
                        llvm::ArrayRef<SourceEdit> edits) {
  if (const auto *rule = access.place_rule) {
    if (!rule->include.empty())
      support_.RequireHeader(rule->include);
    auto place = ConvertIRFragment(rule->body, {}, false);
    if (!place)
      return place.takeError();
    return std::pair(std::move(*place), std::string());
  }
  const auto *target = access.base ? access.base : access.place;
  auto place = access.path == AccessPath::StaticObject ||
                       access.receiver == AccessReceiver::StaticSlot
                   ? llvm::Expected<std::string>(StaticOwner(target))
                   : Operand(target, edits);
  if (!place)
    return place.takeError();
  std::string index;
  if (access.index) {
    auto value = Operand(access.index, edits);
    if (!value)
      return value.takeError();
    index = access.path == AccessPath::FixedArrayElement
                ? "(size_t)(" + *value + ")"
                : PointerOffset(*access.index, std::move(*value), false,
                                access.check_index);
  }
  return std::pair(std::move(*place), std::move(index));
}

llvm::Expected<std::string> Emitter::Render(AccessInfo access,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto result = RenderAccess(access, edits);
  if (!result ||
      (access.kind != AccessKind::Address && access.kind != AccessKind::Decay))
    return result;
  if (access.kind == AccessKind::Address &&
      access.path == AccessPath::CheckedPointer && access.projection.empty() &&
      !access.union_member)
    return result;
  auto type = access.place->getType();
  if (access.kind == AccessKind::Decay)
    type = names_.context().getAsArrayType(type)->getElementType();
  // Ptr/FixedArray/owned record 的目标 sizeof 不再是源 C 的指针步长。
  // 所有取址和数组退化统一在此记录，后续克隆、投影和擦除由运行时保留。
  if (OwnsValue(type) && !type->isIncompleteType())
    return llvm::formatv(
               "c2tc_ptr_with_source_size<{0}>({1}, {2})",
               GetUnboxedTypeAsString(type), *result,
               names_.context().getTypeSizeInChars(type).getQuantity())
        .str();
  return result;
}

llvm::Expected<std::string>
Emitter::RenderAccess(AccessInfo access, llvm::ArrayRef<SourceEdit> edits) {
  if (access.path == AccessPath::CompoundLiteral)
    return CompoundPointer(
        clang::cast<clang::CompoundLiteralExpr>(access.place->IgnoreParens()),
        edits, access.kind == AccessKind::Decay);
  if (access.path == AccessPath::StringLiteral) {
    auto *predefined =
        clang::dyn_cast<clang::PredefinedExpr>(access.place->IgnoreParens());
    auto literal = predefined ? Render(SourceConstant{predefined}, {}, {})
                              : Operand(access.place, edits);
    if (!literal)
      return literal.takeError();
    return RenderLiteralPointer(*literal);
  }
  auto operands = AccessOperands(access, edits);
  if (!operands)
    return operands.takeError();
  auto &[place, index] = *operands;
  auto type = access.place->getType();
  auto value_type = GetUnboxedTypeAsString(
      access.live_volatile_field ? type.getUnqualifiedType() : type);
  if (access.path == AccessPath::TemporaryObject) {
    support_.RequireHeader("expr.th");
    place = llvm::formatv("c2tc_compound_literal<{0}>({1}, &_Mut {2})",
                          GetUnboxedTypeAsString(access.record), place,
                          TemporaryName(access.base))
                .str();
    access.path = AccessPath::CheckedPointer;
    access.receiver = AccessReceiver::Temporary;
  }
  if (access.union_member) {
    auto &ctx = names_.context();
    auto union_type =
        llvm_compat::CanonicalTagType(ctx, access.union_member->getParent());
    if (access.path == AccessPath::UnionValue) {
      support_.RequireHeader("reinterpret.th");
      auto name = GetUnboxedTypeAsString(union_type);
      auto repr = HasAggregateByteRepr(type) ? BorrowByteRepr(ByteRepr(type))
                                             : "nullptr";
      if (type->isFunctionPointerType())
        return PointerCopyResult(
            value_type,
            llvm::formatv(
                "{0} __c2tc_union = {1}; c2tc_byte_repr_decode_into<{2}>({3}, "
                "__c2tc_union.__bytes.object_bytes(), &_Mut __c2tc_value); "
                "c2tc_discard<{4}>(__c2tc_union); ",
                name, place, value_type, repr, name)
                .str());
      return llvm::formatv("({{ {0} __c2tc_union = {1}; {2} __c2tc_value = "
                           "c2tc_byte_repr_decode<{3}>({4}, "
                           "__c2tc_union.__bytes.object_bytes().sub(0, {5})); "
                           "c2tc_discard<{6}>(__c2tc_union); __c2tc_value; })",
                           name, place, value_type, value_type, repr,
                           ctx.getTypeSizeInChars(type).getQuantity(), name)
          .str();
    }
    if (access.kind == AccessKind::Read && !OwnsValue(type) &&
        access.projection.empty() && access.path == AccessPath::ManagedObject) {
      support_.RequireHeader("reinterpret.th");
      if (type->isFunctionPointerType())
        return PointerCopyResult(
            value_type,
            llvm::formatv(
                "c2tc_union_read_into<{0}, {1}>(({2}).clone(), {3}, &_Mut "
                "__c2tc_value); ",
                GetUnboxedTypeAsString(union_type), value_type, place,
                BorrowByteRepr(ByteRepr(type)))
                .str());
      return llvm::formatv("c2tc_union_read<{0}, {1}>(({2}).clone())",
                           GetUnboxedTypeAsString(union_type), value_type,
                           place)
          .str();
    }
    if (access.kind == AccessKind::Write && !access.result_used &&
        type->isRealType() && access.projection.empty() &&
        access.path == AccessPath::ManagedObject) {
      auto *rhs =
          clang::cast<clang::BinaryOperator>(access.operation)->getRHS();
      auto value = Operand(rhs, edits);
      if (!value)
        return value.takeError();
      support_.RequireHeader("reinterpret.th");
      auto write =
          llvm::formatv("c2tc_union_write<{0}, {1}>(({2}).clone(), {3})",
                        GetUnboxedTypeAsString(union_type), value_type, place,
                        std::move(*value))
              .str();
      return access.standalone ? write + ";" : write;
    }
    place = UnionMemberPointer(access, union_type, std::move(place), index);
    if (access.kind == AccessKind::Address)
      return place;
    if (access.kind == AccessKind::Decay)
      return DecayPointer(type, place);
    access.path = AccessPath::CheckedPointer;
    access.receiver = AccessReceiver::Temporary;
    access.projection.clear();
    index.clear();
  }
  if (!access.projection.empty() &&
      (access.kind == AccessKind::Address || access.kind == AccessKind::Decay))
    return ConvertFieldPointer(access, type, access.kind == AccessKind::Decay,
                               std::move(place), index);
  auto field = SelectField(access, edits);
  if (!field)
    return field.takeError();
  switch (access.kind) {
  case AccessKind::Move:
    return std::move(place);
  case AccessKind::Borrow:
    return llvm::formatv("(*({0}).get({1}))", place, index).str();
  case AccessKind::Address:
    support_.RequireHeader("rc.th");
    if (access.path == AccessPath::CheckedPointer)
      return OffsetPointer(place, value_type, index);
    if (access.path == AccessPath::StaticObject)
      return StaticAddress(type, place);
    return llvm::formatv("Ptr<{0}>::from_stack_single(&_Const ({1}))",
                         value_type, place)
        .str();
  case AccessKind::Decay: {
    support_.RequireHeader("rc.th");
    auto element = ArrayElementType(type);
    if (access.path == AccessPath::StaticObject)
      return llvm::formatv("c2tc_ptr_from_stack_array_owned<{0}>({1})", element,
                           place)
          .str();
    if (access.path == AccessPath::ManagedObject)
      return llvm::formatv("c2tc_ptr_from_stack_array<{0}>(&_Const ({1}))",
                           element, place)
          .str();
    return DecayPointer(type, OffsetPointer(place, value_type, index));
  }
  case AccessKind::IsNull:
  case AccessKind::Read:
    support_.RequireHeader("rc.th");
    if (access.path == AccessPath::TemporaryRecord) {
      auto parent = GetUnboxedTypeAsString(access.base->getType());
      auto *member =
          clang::cast<clang::MemberExpr>(access.place->IgnoreParens());
      auto field = "__c2tc_parent." + Name(member->getMemberDecl());
      auto value = access.live_volatile_field
                       ? ReadVolatileField(type, value_type, "&_Const " + field)
                       : OwnsValue(type)
                             ? llvm::formatv("c2tc_clone<{0}>(&_Const {1})",
                                             value_type, field)
                                   .str()
                             : field;
      return llvm::formatv(
                 "({{ {0} __c2tc_parent = {1}; {2} __c2tc_value = {3}; "
                 "c2tc_discard<{4}>(__c2tc_parent); __c2tc_value; })",
                 parent, place, value_type, value, parent)
          .str();
    }
    if (access.pointer_step)
      return llvm::formatv("({0}).read_postfix({1})", place,
                           access.pointer_step->isIncrementOp() ? "true"
                                                                : "false")
          .str();
    if (access.path == AccessPath::IndirectPointerRead) {
      return llvm::formatv("c2tc_ptr_indirect_read<{0}>(&_Const ({1}), 0)",
                           value_type, place)
          .str();
    }
    if (!access.projection.empty())
      return ReadField(access, place, index, std::move(*field));
    if (RequiresBorrowedFunctionCopy(type))
      return ReadBorrowedFunction(access, place, index, value_type);
    if (access.path == AccessPath::FixedArrayElement) {
      const bool copy = !OwnsValue(type);
      if (access.receiver == AccessReceiver::StaticSlot)
        return llvm::formatv("c2tc_value_read_at_owned<{0}>({1}, {2})",
                             value_type, place, index)
            .str();
      if (access.receiver == AccessReceiver::Local) {
        auto element = llvm::formatv("({0}).get({1})", place, index).str();
        return copy ? "(*" + element + ")"
                    : llvm::formatv("c2tc_clone<{0}>({1})", value_type, element)
                          .str();
      }
      if (!copy)
        return llvm::formatv(
                   "c2tc_value_read_at_owned<{0}>(({1}).clone(), {2})",
                   value_type, place, index)
            .str();
      support_.RequireHeader("libc2tc_macros.th");
      if (access.index->HasSideEffects(names_.context()))
        return llvm::formatv("({{ size_t __c2tc_index = {0}; "
                             "C2TC_READ_VALUE_ELEM({1}, get(__c2tc_index)); })",
                             index, place)
            .str();
      return llvm::formatv("C2TC_READ_VALUE_ELEM({0}, get({1}))", place, index)
          .str();
    }
    if (access.path == AccessPath::ManagedObject)
      return ReadValue(value_type, place);
    if (access.path == AccessPath::StaticObject)
      return CopyPointer(std::move(place), type, AccessReceiver::StaticSlot);
    if (access.path == AccessPath::Direct) {
      if (type.isVolatileQualified() && IsCheckedHandle(types_.lookup(type)))
        return llvm::formatv("c2tc_volatile_clone<{0}>(&_Const ({1}))",
                             GetUnboxedTypeAsString(type.getUnqualifiedType()),
                             place)
            .str();
      // A method receiver containing an owning compound literal can be
      // expanded twice by TrustC. Pass its place once through the typed
      // helper.
      if (access.place->HasSideEffects(names_.context()))
        return llvm::formatv("c2tc_clone<{0}>(&_Const ({1}))", value_type,
                             place)
            .str();
      return llvm::formatv("({0}).clone()", place).str();
    }
    if (!index.empty()) {
      if (access.receiver == AccessReceiver::Local)
        return llvm::formatv("({0}).read_at({1})", place, index).str();
      // Keep scalar reads on the live slot when evaluating the index cannot
      // replace that pointer. Effectful indices still capture an owned Ptr
      // before the indexed access, without holding a slot borrow across them.
      if (type->isRealType() && !type.isVolatileQualified() &&
          !access.index->HasSideEffects(names_.context())) {
        if (access.receiver == AccessReceiver::Slot)
          return llvm::formatv(
                     "c2tc_value_ptr_read_at<{0}>(&_Const ({1}), {2})",
                     value_type, place, index)
              .str();
        if (access.receiver == AccessReceiver::StaticSlot)
          return llvm::formatv("c2tc_value_ptr_read_at_owned<{0}>({1}, {2})",
                               value_type, place, index)
              .str();
      }
      auto base =
          CopyPointer(place, "Ptr<" + value_type + ">", access.receiver);
      return llvm::formatv("c2tc_ptr_read_at_owned<{0}>({1}, {2})", value_type,
                           base, index)
          .str();
    }
    switch (access.receiver) {
    case AccessReceiver::Local:
      return llvm::formatv("({0}).read()", place).str();
    case AccessReceiver::Slot:
      return llvm::formatv("c2tc_value_ptr_read<{0}>(&_Const ({1}))",
                           value_type, place)
          .str();
    case AccessReceiver::StaticSlot:
      return llvm::formatv("c2tc_value_ptr_read_owned<{0}>({1})", value_type,
                           place)
          .str();
    case AccessReceiver::Temporary:
      return llvm::formatv("c2tc_ptr_read_owned<{0}>({1})", value_type, place)
          .str();
    }
    llvm_unreachable("[C2TC-INTERNAL] unknown pointer receiver");
  case AccessKind::Write: {
    if (access.bit_field)
      return WriteBitField(access, place, index, *field, edits);
    auto *rhs = clang::cast<clang::BinaryOperator>(access.operation)->getRHS();
    auto value = Operand(rhs, edits);
    if (!value)
      return value.takeError();
    return Write(access, place, std::move(*value), value_type,
                 rhs->HasSideEffects(names_.context()), index, *field);
  }
  case AccessKind::ReadWrite:
    if (access.bit_field)
      return WriteBitField(access, place, index, *field, edits);
    return Update(access, place, value_type, index, *field, edits);
  }
  llvm_unreachable("[C2TC-INTERNAL] unknown access");
}

// Same result slot as ConverterRefCount::PointerCopyResult.
std::string Emitter::PointerCopyResult(const std::string &type,
                                       std::string copy) {
  support_.RequireHeader("libc2tc_macros.th");
  return llvm::formatv("({{ {0} __c2tc_result = nullptr; C2TC_EXPR_SCOPE {{ "
                       "{0} __c2tc_value = nullptr; {1} "
                       "__c2tc_result = __c2tc_value; } __c2tc_result; })",
                       type, copy)
      .str();
}

std::string Emitter::ReadBorrowedFunction(AccessInfo access, std::string place,
                                          const std::string &index,
                                          const std::string &type) {
  auto copy = [&](const std::string &source) {
    return llvm::formatv(
               "c2tc_pointer_copy_into<{0}>({1}, &_Mut __c2tc_value); ", type,
               source)
        .str();
  };
  if (access.path == AccessPath::FixedArrayElement) {
    if (access.receiver == AccessReceiver::Local)
      return PointerCopyResult(
          type, copy(llvm::formatv("({0}).get({1})", place, index).str()));
    auto array = "FixedArray<" + type + ">";
    const bool stored = access.receiver == AccessReceiver::StaticSlot;
    return PointerCopyResult(
        type,
        llvm::formatv(
            "size_t __c2tc_index = {0}; {1}{{ "
            "RefImmut<{2}> __c2tc_guard = ({3}).deref()->borrow_immut(); "
            "{4} } {5}",
            index,
            stored
                ? llvm::formatv("Value<{0}> __c2tc_array = {1}; ", array, place)
                      .str()
                : std::string(),
            array, stored ? "__c2tc_array" : place,
            copy("__c2tc_guard.deref()->get(__c2tc_index)"),
            stored ? llvm::formatv("c2tc_discard<Value<{0}>>(__c2tc_array); ",
                                   array)
                         .str()
                   : std::string())
            .str());
  }
  if (access.path == AccessPath::Direct)
    return PointerCopyResult(type, copy("&_Const (" + place + ")"));
  support_.RequireHeader("field.th");
  auto root = "Value<" + type + ">";
  if (access.path == AccessPath::ManagedObject)
    place = llvm::formatv("({0}).clone()", place).str();
  else if (access.path == AccessPath::CheckedPointer) {
    root = "Ptr<" + type + ">";
    place = CopyPointer(std::move(place), root, access.receiver);
    if (!index.empty()) {
      root = "ElemPlace<" + type + ">";
      place =
          llvm::formatv("c2tc_elem_place<{0}>({1}, {2})", type, place, index)
              .str();
    }
  }
  return PointerCopyResult(
      type, llvm::formatv(
                "c2tc_place_read_pointer<{0}, {1}>({2}, &_Mut __c2tc_value); ",
                root, type, place)
                .str());
}

std::string Emitter::UnionMemberPointer(const AccessInfo &access,
                                        clang::QualType type, std::string place,
                                        const std::string &index) {
  auto &ctx = names_.context();
  auto from = ctx.getPointerType(type);
  auto to = ctx.getPointerType(access.union_member->getType());
  auto name = GetUnboxedTypeAsString(type);
  auto receiver = AccessReceiver::Temporary;
  if (!access.projection.empty())
    place = ConvertFieldPointer(access, type, false, std::move(place), index);
  else if (access.path == AccessPath::ManagedObject)
    place =
        llvm::formatv("Ptr<{0}>::from_stack_single(&_Const ({1}))", name, place)
            .str();
  else if (access.path == AccessPath::StaticObject) {
    support_.RequireHeader("static_storage.th");
    place =
        llvm::formatv("c2tc_ptr_from_value_owned<{0}>({1})", name, place).str();
  } else if (index.empty()) {
    receiver = access.receiver;
  } else {
    place =
        IndexedRecordPointer(access.receiver, name, std::move(place), index);
  }
  return BuildPointerCastCall(from, to, receiver, std::move(place));
}

std::string Emitter::ConvertFieldPointer(const AccessInfo &access,
                                         clang::QualType type, bool elements,
                                         std::string place,
                                         const std::string &index) {
  support_.RequireHeader("rc.th");
  auto projected =
      elements ? names_.context().getAsArrayType(type)->getElementType() : type;
  auto element = GetUnboxedTypeAsString(projected);
  auto root = GetUnboxedTypeAsString(access.record);
  auto layout = LayoutType(*access.record->getAsRecordDecl()) + "::record()";
  const auto offset = FieldOffset(access);
  const auto suffix = elements ? "array_field_ptr" : "field_ptr";
  if (access.path == AccessPath::ManagedObject)
    return llvm::formatv("c2tc_value_{0}<{1}, {2}>(&_Const ({3}), {4}, {5})",
                         suffix, root, element, place, layout, offset)
        .str();
  auto repr = HasAggregateByteRepr(projected)
                  ? BorrowByteRepr(ByteRepr(projected))
                  : "nullptr";
  if (access.path == AccessPath::CheckedPointer &&
      access.receiver == AccessReceiver::Local && index.empty()) {
    if (repr == "nullptr")
      return llvm::formatv("c2tc_{0}<{1}, {2}>(&_Const ({3}), {4}, {5})",
                           suffix, root, element, place, layout, offset)
          .str();
    return llvm::formatv("c2tc_project_record_field<{0}, {1}, {2}>(&_Const "
                         "({3}), {4}, {5}, {6})",
                         root, element, elements ? "true" : "false", place,
                         layout, offset, repr)
        .str();
  }
  if (access.path == AccessPath::StaticObject) {
    support_.RequireHeader("static_storage.th");
    place =
        llvm::formatv("c2tc_ptr_from_value_owned<{0}>({1})", root, place).str();
  } else {
    place =
        IndexedRecordPointer(access.receiver, root, std::move(place), index);
  }
  return llvm::formatv("c2tc_project_owned_record_field<{0}, {1}, {2}>({3}, "
                       "{4}, {5}, {6})",
                       root, element, elements ? "true" : "false", place,
                       layout, offset, repr)
      .str();
}

std::string Emitter::IndexedRecordPointer(AccessReceiver receiver,
                                          const std::string &record,
                                          std::string place,
                                          const std::string &index) {
  if (receiver == AccessReceiver::Local && !index.empty())
    return llvm::formatv("({0}).offset_by({1})", place, index).str();
  auto pointer = CopyPointer(std::move(place), "Ptr<" + record + ">", receiver);
  return index.empty() ? pointer : OffsetPointer(pointer, record, index);
}

std::string Emitter::ReadVolatileField(clang::QualType type,
                                       const std::string &name,
                                       const std::string &position) {
  auto setup =
      llvm::formatv("const volatile {0} *_Borrow __c2tc_volatile_slot = "
                    "c2tc_volatile_ref<{1}>({2}); ",
                    name, name, position)
          .str();
  if (type->isFunctionPointerType())
    return PointerCopyResult(name,
                             setup + "__c2tc_value = *__c2tc_volatile_slot; ");
  return llvm::formatv("({{ {0} {1} __c2tc_value = *__c2tc_volatile_slot; "
                       "__c2tc_value; })",
                       setup, name)
      .str();
}

std::string Emitter::ReadField(const AccessInfo &access, std::string place,
                               const std::string &index, FieldSelection field) {
  if (access.follow_pointer_field) {
    support_.RequireHeader("libc2tc_macros.th");
    return llvm::formatv("C2TC_READ_VALUE_FIELD_PTR({0}, {1})", place,
                         field.path)
        .str();
  }
  if (access.UsesFieldHelper(types_)) {
    auto helper = FieldHelper(access);
    auto action = access.kind == AccessKind::IsNull ? "is_null" : "read";
    if (access.path == AccessPath::ManagedObject ||
        (access.path == AccessPath::CheckedPointer &&
         access.receiver == AccessReceiver::Local && index.empty()))
      return llvm::formatv("{0}_{1}(&_Const ({2}))", helper, action, place)
          .str();
    if (access.path == AccessPath::CheckedPointer)
      place = IndexedRecordPointer(access.receiver,
                                   GetUnboxedTypeAsString(access.record),
                                   std::move(place), index);
    return llvm::formatv("{0}_{1}_value({2})", helper, action, place).str();
  }
  auto type = access.place->getType();
  const bool live = access.live_volatile_field;
  auto name = GetUnboxedTypeAsString(live ? type.getUnqualifiedType() : type);
  const bool borrowed_copy = RequiresBorrowedFunctionCopy(type) ||
                             (live && type->isFunctionPointerType());
  auto evaluate = [&](std::string value) {
    if (field.setup.empty())
      return value;
    return llvm::formatv("({{ {0}{1} __c2tc_value = {2}; __c2tc_value; })",
                         field.setup, name, value)
        .str();
  };
  if (access.path == AccessPath::CheckedPointer &&
      access.receiver == AccessReceiver::Local &&
      access.record->isConstantArrayType() && access.projection.size() == 1 &&
      !borrowed_copy) {
    support_.RequireHeader("field.th");
    return evaluate(
        llvm::formatv("c2tc_ptr_index_read<{0}, {1}>(&_Const ({2}), {3}, {4})",
                      GetUnboxedTypeAsString(access.record), name, place,
                      index.empty() ? "0" : index, field.last_index)
            .str());
  }
  auto read = [&](const std::string &base) {
    if (live)
      return ReadVolatileField(type, name, field.Slot(base, false));
    if (OwnsValue(type))
      return llvm::formatv("c2tc_clone<{0}>({1})", name,
                           field.Slot(base, false))
          .str();
    if (borrowed_copy)
      return PointerCopyResult(
          name, llvm::formatv(
                    "c2tc_pointer_copy_into<{0}>({1}, &_Mut __c2tc_value); ",
                    name, field.Slot(base, false))
                    .str());
    auto selected = base + field.path;
    return field.element ? "(*" + selected + ")" : selected;
  };
  if (access.path == AccessPath::DirectProjection)
    return evaluate("(" + read("(" + place + ").") + ")");
  if (access.path == AccessPath::FixedArrayElement) {
    auto offset = index;
    if (access.index->HasSideEffects(names_.context()) ||
        !field.setup.empty()) {
      field.setup.insert(
          0, llvm::formatv("size_t __c2tc_index = {0}; ", index).str());
      offset = "__c2tc_index";
    }
    return evaluate(
        read(llvm::formatv("({0}).get({1})->", place, offset).str()));
  }
  if (access.path == AccessPath::ManagedObject && !OwnsValue(type) &&
      !borrowed_copy && !live && !access.bit_field) {
    support_.RequireHeader("libc2tc_macros.th");
    auto value = evaluate(llvm::formatv("C2TC_READ_VALUE_{0}({1}, {2})",
                                        field.element ? "ELEM" : "FIELD", place,
                                        field.path)
                              .str());
    // Materialize the enum before a surrounding conditional uses it.
    if (type->isEnumeralType())
      return llvm::formatv("(({0})({1}))", name, value).str();
    return value;
  }
  auto root = GetUnboxedTypeAsString(access.record);
  std::string guard = "RefImmut<" + root + ">";
  std::string cleanup;
  if (access.path == AccessPath::CheckedPointer) {
    if (access.receiver != AccessReceiver::Local) {
      field.setup +=
          llvm::formatv("Ptr<{0}> __c2tc_target = {1}; ", root,
                        CopyPointer(std::move(place), "Ptr<" + root + ">",
                                    access.receiver))
              .str();
      cleanup =
          llvm::formatv("c2tc_discard<Ptr<{0}>>(__c2tc_target); ", root).str();
      place = "__c2tc_target";
    }
    if (!borrowed_copy) {
      field.setup +=
          llvm::formatv(
              "{0}(({1}), &_Const ({2}), ({3}), __c2tc_record, {{ {4} }); ",
              live ? "C2TC_WITH_LIVE_READ_AT" : "C2TC_WITH_READ_AT", root,
              place, index.empty() ? "0" : index,
              CaptureResult(type, name, true, read("__c2tc_record->")) + ";")
              .str();
      return ScopedResult("{ " + field.setup + cleanup + " }", name, type,
                          true);
    }
    auto upgrade = index.empty() ? "upgrade()" : "upgrade_at(" + index + ")";
    field.setup += llvm::formatv("StrongPtr<{0}> __c2tc_root = ({1}).{2}; ",
                                 root, place, upgrade)
                       .str();
    cleanup.insert(
        0, llvm::formatv("c2tc_discard<StrongPtr<{0}>>(__c2tc_root); ", root)
               .str());
    guard = "BorrowRef<" + root + ">";
    place = live ? "__c2tc_root.borrow_live()" : "__c2tc_root.borrow()";
  } else {
    if (access.path == AccessPath::StaticObject) {
      field.setup +=
          llvm::formatv("Value<{0}> __c2tc_target = {1}; ", root, place).str();
      cleanup = llvm::formatv("c2tc_discard<Value<{0}>>(__c2tc_target); ", root)
                    .str();
      place = "__c2tc_target";
    }
    place = "(" + place + ").deref()->borrow_immut()";
  }
  field.setup +=
      llvm::formatv("{0} __c2tc_guard = {1}; {2} __c2tc_field_value = {3}; "
                    "c2tc_discard<{4}>(__c2tc_guard); {5}",
                    guard, place, name, read("__c2tc_guard.deref()->"), guard,
                    cleanup)
          .str();
  return evaluate("__c2tc_field_value");
}

std::string Emitter::PointerOffset(const clang::Expr &expr, std::string value,
                                   bool negate, bool check) {
  const auto sign = negate ? "-" : "";
  if (!check)
    return llvm::formatv("{0}(ptrdiff_t)({1})", sign, value).str();
  support_.RequireHeader("rc.th");
  return llvm::formatv("c2tc_checked_offset<{0}, {1}>({2})",
                       GetUnboxedTypeAsString(expr.getType()), negate,
                       std::move(value))
      .str();
}

std::string Emitter::OffsetPointer(const std::string &pointer,
                                   const std::string &type,
                                   const std::string &index) {
  if (index.empty())
    return "(" + pointer + ")";
  return llvm::formatv("c2tc_ptr_offset_by_owned<{0}>({1}, {2})", type, pointer,
                       index)
      .str();
}

std::string Emitter::WithPointerSlot(AccessReceiver receiver,
                                     const std::string &type,
                                     const std::string &place,
                                     std::string body) {
  support_.RequireHeader("libc2tc_macros.th");
  const bool stored = receiver == AccessReceiver::StaticSlot;
  return llvm::formatv(
             "C2TC_WITH_VALUE_PTR{0}(({1}), {2}, __c2tc_ptr, {{ {3} }); ",
             stored ? "_OWNED" : "", type,
             stored ? place : "&_Const (" + place + ")", body)
      .str();
}

// 先取得可借用的指针句柄；临时句柄在操作完成后释放。
std::string Emitter::WithBorrowedPointer(AccessReceiver receiver,
                                         const std::string &type,
                                         const std::string &place,
                                         const auto &use) {
  if (receiver == AccessReceiver::StaticSlot ||
      receiver == AccessReceiver::Slot)
    return WithPointerSlot(receiver, type, place, use("__c2tc_ptr"));
  if (receiver == AccessReceiver::Local)
    return use("&_Const (" + place + ")");
  return llvm::formatv("Ptr<{0}> __c2tc_target = {1}; ", type, place).str() +
         use("&_Const __c2tc_target") +
         llvm::formatv("c2tc_discard<Ptr<{0}>>(__c2tc_target); ", type).str();
}

std::string Emitter::WithPointerMutation(AccessReceiver receiver,
                                         const std::string &type,
                                         const std::string &place,
                                         const std::string &index,
                                         const std::string &name,
                                         const std::string &body, bool live) {
  support_.RequireHeader("libc2tc_macros.th");
  std::string setup;
  if (!index.empty())
    setup = llvm::formatv("ptrdiff_t __c2tc_index = {0}; ", index).str();
  auto mutate = [&](const std::string &pointer) {
    if (live)
      return llvm::formatv(
                 "C2TC_WITH_LIVE_MUT_AT(({0}), {1}, {2}, {3}, {{ {4} }); ",
                 type, pointer, index.empty() ? "0" : "__c2tc_index", name,
                 body)
          .str();
    return llvm::formatv("C2TC_WITH_MUT{0}(({1}), {2}, {3}{4}, {{ {5} }); ",
                         index.empty() ? "" : "_AT", type, pointer,
                         index.empty() ? "" : "__c2tc_index, ", name, body)
        .str();
  };
  return setup + WithBorrowedPointer(receiver, type, place, mutate);
}

std::string Emitter::ScopedAccess(AccessInfo access, std::string body,
                                  const std::string &type) {
  auto block = "{ " + body + " }";
  if (access.standalone)
    return block;
  return ScopedResult(block, type, access.place->getType(), access.result_used);
}

// Assignment always has its converted RHS. Keep that owned value outside
// the cleanup scope and hand it out directly after the write has finished.
std::string Emitter::ScopedWrite(AccessInfo access, std::string initial,
                                 std::string body, const std::string &type) {
  if (access.result_used && OwnsValue(access.place->getType())) {
    support_.RequireHeader("libc2tc_macros.th");
    return llvm::formatv("({{ {0} C2TC_EXPR_SCOPE {{ {1} } __c2tc_rhs; })",
                         initial, body)
        .str();
  }
  return ScopedAccess(access, initial + body + WriteResult(access, type), type);
}

std::string Emitter::ScopedResult(const std::string &block,
                                  const std::string &type,
                                  clang::QualType source_type, bool used) {
  support_.RequireHeader("libc2tc_macros.th");
  auto scope = "C2TC_EXPR_SCOPE " + block;
  if (!used)
    return "({ " + scope + " })";
  if (OwnsValue(source_type)) {
    support_.RequireHeader("expr.th");
    return llvm::formatv("option_unwrap<{0}>(({{ Option<{1}> __c2tc_result = "
                         "Option<{2}>::None(); "
                         "{3} __c2tc_result; }))",
                         type, type, type, scope)
        .str();
  }
  return llvm::formatv("({{ {0} __c2tc_result = {1}; {2} __c2tc_result; })",
                       type, GetDefaultAsString(source_type, type), scope)
      .str();
}

std::string Emitter::TemporaryName(const clang::Expr *value) {
  auto [item, inserted] = temporary_names_.try_emplace(value);
  if (inserted)
    item->second =
        "__c2tc_temporary_" + std::to_string(temporary_names_.size());
  return item->second;
}

llvm::Expected<std::string> Emitter::Render(const TemporaryStorage &storage,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  support_.RequireHeader("expr.th");
  auto value = Operand(storage.expression, edits);
  if (!value)
    return value.takeError();
  std::string setup;
  for (auto *object : storage.values) {
    auto type = GetUnboxedTypeAsString(object->getType());
    setup +=
        llvm::formatv("Option<Value<{0}>> {1} = Option<Value<{2}>>::None(); ",
                      type, TemporaryName(object), type)
            .str();
  }
  auto source_type = storage.expression->getType();
  auto type = GetUnboxedTypeAsString(source_type);
  // Unused values have already been discarded by the expression plan.
  setup += storage.result_used
               ? CaptureResult(source_type, type, true, std::move(*value))
               : std::move(*value);
  setup += "; ";
  // Explicitly consume owners before a condition hands control to its body;
  // TrustC may otherwise defer a GNU-expression local's implicit cleanup.
  for (auto *object : llvm::reverse(storage.values)) {
    auto type = GetUnboxedTypeAsString(object->getType());
    setup += llvm::formatv("c2tc_discard<Option<Value<{0}>>>({1}); ", type,
                           TemporaryName(object))
                 .str();
  }
  return ScopedResult("{ " + setup + " }", type, source_type,
                      storage.result_used);
}

std::string Emitter::CaptureResult(clang::QualType source_type,
                                   const std::string &type, bool used,
                                   std::string expression) const {
  if (OwnsValue(source_type))
    return used ? llvm::formatv(
                      "c2tc_option_insert<{0}>(&_Mut __c2tc_result, {1})", type,
                      expression)
                      .str()
                : llvm::formatv("c2tc_discard<{0}>({1})", type, expression)
                      .str();
  return used ? "__c2tc_result = " + expression : expression;
}

llvm::Expected<std::string> Emitter::Render(const clang::BinaryOperator *comma,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto lhs = Operand(comma->getLHS(), edits);
  if (!lhs)
    return lhs.takeError();
  auto rhs = Operand(comma->getRHS(), edits);
  if (!rhs)
    return rhs.takeError();
  // Materialize the owning result in a typed slot so TrustC can resolve
  // generic calls in the second operand.
  return llvm::formatv("({{ {0}; {1} __c2tc_comma_result = {2}; "
                       "__c2tc_comma_result; })",
                       *lhs, GetUnboxedTypeAsString(comma->getType()), *rhs)
      .str();
}

llvm::Expected<std::string> Emitter::Render(StatementExpression expr,
                                            clang::CharSourceRange,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto range = clang::CharSourceRange::getTokenRange(
      expr.operation->getSubStmt()->getSourceRange());
  auto block = Compose(range, edits);
  if (!block)
    return block.takeError();
  auto type = expr.operation->getType();
  return ScopedResult(*block, GetUnboxedTypeAsString(type), type,
                      expr.value != nullptr);
}

llvm::Expected<std::string> Emitter::Render(StatementResult result,
                                            clang::CharSourceRange range,
                                            llvm::ArrayRef<SourceEdit> edits) {
  auto value = source_.Compose(range, edits);
  if (!value)
    return value.takeError();
  auto type = result.value->getType();
  auto operand = std::move(*value);
  return CaptureResult(type,
                       OwnsValue(type) ? GetUnboxedTypeAsString(type) : "",
                       true, std::move(operand));
}

std::string Emitter::Write(AccessInfo access, const std::string &place,
                           std::string rhs, const std::string &type,
                           bool effects, const std::string &index,
                           const FieldSelection &field) {
  support_.RequireHeader("rc.th");
  if (access.path == AccessPath::FixedArrayElement ||
      !access.projection.empty() ||
      (access.path != AccessPath::Direct &&
       RequiresBorrowedFunctionCopy(access.place->getType())))
    return WriteProjection(access, place, type, index, field, std::move(rhs));
  std::string initial;
  std::string setup;
  std::string finish;
  auto target = place;
  const bool temporary = access.path == AccessPath::CheckedPointer &&
                         access.receiver == AccessReceiver::Temporary;
  const bool stored = access.path == AccessPath::StaticObject;
  const bool slot = access.path == AccessPath::CheckedPointer &&
                    (access.receiver == AccessReceiver::Slot ||
                     access.receiver == AccessReceiver::StaticSlot);
  const bool keep_result = access.result_used;
  const auto *assignment =
      clang::dyn_cast<clang::BinaryOperator>(access.operation);
  const bool reads_target =
      assignment && access.path == AccessPath::Direct &&
      OwnsValue(access.place->getType()) &&
      ReferToCommonVar(access.place, assignment->getRHS());
  if (temporary || stored || keep_result || reads_target ||
      (slot && !index.empty()) ||
      (effects && access.path == AccessPath::CheckedPointer &&
       access.receiver == AccessReceiver::Local)) {
    initial = llvm::formatv("{0} __c2tc_rhs = {1}; ", type, rhs).str();
    rhs = "__c2tc_rhs";
  }
  if (keep_result && OwnsValue(access.place->getType()))
    rhs = llvm::formatv("c2tc_clone<{0}>(&_Const __c2tc_rhs)", type).str();
  if (!index.empty())
    setup += llvm::formatv("ptrdiff_t __c2tc_index = {0}; ", index).str();
  if (temporary) {
    auto pointer = "Ptr<" + type + ">";
    setup += llvm::formatv("{0} __c2tc_target = {1}; ", pointer, place).str();
    target = "__c2tc_target";
    if (!access.standalone)
      finish =
          llvm::formatv("c2tc_discard<{0}>(__c2tc_target); ", pointer).str();
  } else if (stored) {
    setup +=
        llvm::formatv("Value<{0}> __c2tc_target = {1}; ", type, place).str();
    target = "__c2tc_target";
    if (!access.standalone)
      finish = llvm::formatv("c2tc_discard<Value<{0}>>(__c2tc_target); ", type)
                   .str();
  }
  std::string write;
  if (access.path == AccessPath::Direct)
    write = llvm::formatv("{0} = {1}", target, rhs).str();
  else if (access.path == AccessPath::ManagedObject || stored)
    write = WriteValue(type, target, rhs);
  else if (slot) {
    if (!index.empty())
      return ScopedWrite(
          access, initial,
          setup +
              WithPointerSlot(
                  access.receiver, type, target,
                  llvm::formatv("__c2tc_ptr->write_at(__c2tc_index, {0});", rhs)
                      .str()),
          type);
    support_.RequireHeader("libc2tc_macros.th");
    write = access.receiver == AccessReceiver::StaticSlot
                ? llvm::formatv("C2TC_WRITE_VALUE_PTR_OWNED(({0}), {1}, {2})",
                                type, target, rhs)
                      .str()
                : llvm::formatv("C2TC_WRITE_VALUE_PTR(({0}), "
                                "&_Const ({1}), {2})",
                                type, target, rhs)
                      .str();
  } else
    write = index.empty() ? llvm::formatv("({0}).write({1})", target, rhs).str()
                          : llvm::formatv("({0}).write_at(__c2tc_index, {1})",
                                          target, rhs)
                                .str();
  if (initial.empty() && setup.empty() && !slot)
    return access.standalone ? write + ";" : write;
  return ScopedWrite(access, initial, setup + write + "; " + finish, type);
}

std::string
Emitter::WriteProjection(AccessInfo access, const std::string &place,
                         const std::string &type, const std::string &index,
                         const FieldSelection &field, std::string rhs) {
  auto initial = llvm::formatv("{0} __c2tc_rhs = {1}; ", type, rhs).str();
  std::string setup;
  if (access.UsesFieldWrite(types_)) {
    support_.RequireHeader("field.th");
    auto root = GetUnboxedTypeAsString(access.record);
    auto getter = FieldHelper(access) + "_get_mut<" + root + ">";
    auto operation = "c2tc_field_write";
    std::string coordinate;
    if (access.WritesIntegerField()) {
      operation = "c2tc_field_write_at";
      coordinate = llvm::formatv("{0}, ", FieldOffset(access)).str();
    }
    auto write = [&](const std::string &pointer, const std::string &value) {
      return llvm::formatv("{0}<{1}, {2}>({3}, {4}{5}, {6})", operation, root,
                           type, pointer, coordinate, getter, value)
          .str();
    };
    auto *assignment = clang::cast<clang::BinaryOperator>(access.operation);
    // Convert the RHS before acquiring the parent's mutable borrow.
    if (!access.result_used && access.receiver == AccessReceiver::Local &&
        index.empty() && !OwnsValue(access.place->getType()) &&
        !assignment->getRHS()->HasSideEffects(names_.context())) {
      auto expression = write("&_Const (" + place + ")", rhs);
      return access.standalone ? expression + ";" : expression;
    }
    // The field receives a clone when the assignment result owns a handle.
    auto next =
        access.result_used && OwnsValue(access.place->getType())
            ? llvm::formatv("c2tc_clone<{0}>(&_Const __c2tc_rhs)", type).str()
            : "__c2tc_rhs";
    auto borrow = [&](const std::string &pointer) {
      return write(pointer, next) + "; ";
    };
    if (!index.empty()) {
      auto position = IndexedRecordPointer(access.receiver, root, place, index);
      return ScopedWrite(access, initial,
                         WithBorrowedPointer(AccessReceiver::Temporary, root,
                                             position, borrow),
                         type);
    }
    return ScopedWrite(
        access, initial,
        WithBorrowedPointer(access.receiver, root, place, borrow), type);
  }
  if (!access.result_used && access.path == AccessPath::FixedArrayElement &&
      access.projection.empty() &&
      !RequiresBorrowedFunctionCopy(access.place->getType()) &&
      (access.receiver == AccessReceiver::Slot ||
       access.receiver == AccessReceiver::StaticSlot)) {
    const bool owned = access.receiver == AccessReceiver::StaticSlot;
    return ScopedAccess(
        access,
        initial + llvm::formatv("size_t __c2tc_index = {0}; {1}<{2}>({3}, "
                                "__c2tc_index, __c2tc_rhs);",
                                index,
                                owned ? "c2tc_value_write_at_owned"
                                      : "c2tc_value_write_at",
                                type, owned ? place : "&_Const (" + place + ")")
                      .str(),
        type);
  }
  if (!access.result_used && !field.path.empty() && !field.element &&
      !access.live_volatile_field) {
    const bool replace = OwnsValue(access.place->getType());
    if (access.path == AccessPath::StaticObject && field.setup.empty() &&
        !replace) {
      support_.RequireHeader("libc2tc_macros.th");
      // Preserve the destination conversion before the macro deduces its RHS.
      if (access.place->getType()->isArithmeticType() ||
          access.place->getType()->isEnumeralType())
        rhs = llvm::formatv("({0})({1})", type, rhs).str();
      auto write =
          llvm::formatv("C2TC_WRITE_VALUE_FIELD_OWNED(({0}), {1}, ({2}));",
                        place, field.path, rhs)
              .str();
      return access.standalone ? write
                               : ScopedAccess(access, std::move(write), type);
    }
    if (access.path == AccessPath::ManagedObject) {
      support_.RequireHeader("libc2tc_macros.th");
      return ScopedAccess(access,
                          initial + field.setup +
                              llvm::formatv("{0}({1}, {2}, "
                                            "__c2tc_rhs);",
                                            replace ? "C2TC_REPLACE_VALUE_FIELD"
                                                    : "C2TC_WRITE_VALUE_FIELD",
                                            place, field.path)
                                  .str(),
                          type);
    }
    if (access.path == AccessPath::StaticObject && field.setup.empty() &&
        replace) {
      support_.RequireHeader("libc2tc_macros.th");
      auto root = GetUnboxedTypeAsString(access.record);
      return ScopedAccess(
          access,
          initial +
              llvm::formatv(
                  "Value<{0}> __c2tc_target = {1}; "
                  "C2TC_REPLACE_VALUE_FIELD(__c2tc_target, {2}, __c2tc_rhs); "
                  "c2tc_discard<Value<{3}>>(__c2tc_target);",
                  root, place, field.path, root)
                  .str(),
          type);
    }
  }
  std::string write = "*__c2tc_slot = __c2tc_rhs;";
  if (!access.live_volatile_field &&
      RequiresBorrowedFunctionCopy(access.place->getType())) {
    if (access.projection.empty() && access.path == AccessPath::CheckedPointer)
      return WriteBorrowedFunctionPointer(access, place, type, index,
                                          initial + setup);
    write = llvm::formatv("c2tc_pointer_copy_into<{0}>(&_Const __c2tc_rhs, "
                          "__c2tc_slot);",
                          type)
                .str();
  } else if (OwnsValue(access.place->getType())) {
    auto replacement = "__c2tc_rhs";
    if (access.result_used) {
      setup += llvm::formatv(
                   "{0} __c2tc_next = c2tc_clone<{1}>(&_Const __c2tc_rhs); ",
                   type, type)
                   .str();
      replacement = "__c2tc_next";
    }
    const bool direct_statement =
        access.path == AccessPath::DirectProjection && access.standalone;
    auto slot =
        direct_statement ? field.Slot(place + ".", true) : "__c2tc_slot";
    write = llvm::formatv("safe_swap<{0}>({1}, &_Mut {2});", type, slot,
                          replacement)
                .str();
    if (direct_statement)
      return ScopedAccess(access, initial + setup + field.setup + write, type);
    write += llvm::formatv(" c2tc_discard<{0}>({1});", type, replacement).str();
  }
  auto mutate = WithPositionMutation(access, place, type, index, field, write);
  return ScopedWrite(access, initial, setup + mutate, type);
}

llvm::Expected<std::string>
Emitter::WriteBitField(AccessInfo access, const std::string &place,
                       const std::string &index, const FieldSelection &field,
                       llvm::ArrayRef<SourceEdit> edits) {
  const auto type = access.place->getType();
  const auto name = GetUnboxedTypeAsString(type);
  const auto *update = clang::dyn_cast<clang::UnaryOperator>(access.operation);
  std::string setup;
  std::string operation;
  if (!update) {
    const auto *assignment =
        clang::cast<clang::BinaryOperator>(access.operation);
    const auto *rhs = assignment->getRHS();
    auto value = Operand(rhs, edits);
    if (!value)
      return value.takeError();
    setup = llvm::formatv("{0} __c2tc_rhs = {1}; ",
                          GetUnboxedTypeAsString(rhs->getType()), *value)
                .str();
    operation = " " + assignment->getOpcodeStr().str() + " __c2tc_rhs";
  } else {
    operation = clang::UnaryOperator::getOpcodeStr(update->getOpcode()).str();
  }
  setup += field.setup;
  auto mutate = [&](const std::string &base) {
    auto target = base + field.path;
    std::string text;
    const bool old_value = update && update->isPostfix();
    if (access.result_used && old_value)
      text = CaptureResult(type, name, true, target) + "; ";
    text += target + operation + "; ";
    if (access.result_used && !old_value)
      text += CaptureResult(type, name, true, target) + "; ";
    return text;
  };
  const auto root = GetUnboxedTypeAsString(access.record);
  if (access.path == AccessPath::DirectProjection)
    setup += mutate("(" + place + ").");
  else if (access.path == AccessPath::CheckedPointer)
    setup += WithPointerMutation(access.receiver, root, place, index,
                                 "__c2tc_record", mutate("__c2tc_record->"));
  else {
    access.projection.clear();
    setup += WithPositionMutation(access, place, root, index, {},
                                  mutate("__c2tc_slot->"));
  }
  return ScopedAccess(access, std::move(setup), name);
}

std::string Emitter::WithPositionMutation(AccessInfo access,
                                          const std::string &place,
                                          const std::string &type,
                                          const std::string &index,
                                          const FieldSelection &field,
                                          const std::string &body) {
  if (!access.projection.empty())
    return WithField(access, place, type, index, field, body);
  if (access.path == AccessPath::FixedArrayElement)
    return WithArrayElement(access, place, type, index, body);
  if (access.path == AccessPath::CheckedPointer)
    return WithPointerMutation(access.receiver, type, place, index,
                               "__c2tc_slot", body);
  return WithValueMutation(type, place, type, "__c2tc_guard.deref()", body,
                           access.path == AccessPath::StaticObject);
}

// As in ConverterRefCount::EmitProjectionUpdate, use the borrowed callback
// for native function pointer slots, including those with owned parameters.
std::string Emitter::WriteBorrowedFunctionPointer(AccessInfo access,
                                                  const std::string &place,
                                                  const std::string &type,
                                                  const std::string &index,
                                                  std::string setup) {
  if (access.result_used)
    setup += llvm::formatv("{0} __c2tc_next = __c2tc_rhs; ", type).str();
  if (!index.empty())
    setup += llvm::formatv("ptrdiff_t __c2tc_index = {0}; ", index).str();
  auto write = [&](const std::string &pointer) {
    return llvm::formatv(
               "c2tc_ptr_with_mut{0}<{1}, void, {2}>({3}, {4}safe_swap<{5}>, "
               "&_Mut {6}); ",
               index.empty() ? "" : "_at", type, type, pointer,
               index.empty() ? "" : "__c2tc_index, ", type,
               access.result_used ? "__c2tc_next" : "__c2tc_rhs")
        .str();
  };
  setup += WithBorrowedPointer(access.receiver, type, place, write);
  return ScopedAccess(access, setup + WriteResult(access, type), type);
}

std::string Emitter::WithArrayElement(AccessInfo access,
                                      const std::string &place,
                                      const std::string &type,
                                      const std::string &index,
                                      std::string body) {
  auto setup = llvm::formatv("size_t __c2tc_index = {0}; ", index).str();
  auto select = ".get_mut(__c2tc_index)";
  if (access.receiver == AccessReceiver::Local)
    return setup +
           llvm::formatv("{{ {0} *_Borrow __c2tc_slot = ({1}){2}; {3} } ", type,
                         place, select, body)
               .str();
  auto root = "FixedArray<" + type + ">";
  return setup +
         WithValueMutation(root, place, type,
                           "__c2tc_guard.deref()->get_mut(__c2tc_index)", body,
                           access.receiver == AccessReceiver::StaticSlot);
}

std::string Emitter::WithField(AccessInfo access, const std::string &place,
                               const std::string &type,
                               const std::string &index,
                               const FieldSelection &field,
                               const std::string &body) {
  auto slot_type = access.live_volatile_field ? "volatile " + type : type;
  auto slot_at = [&](const std::string &base) {
    auto slot = field.Slot(base, true);
    return access.live_volatile_field
               ? llvm::formatv("c2tc_volatile_mut<{0}>({1})", type, slot).str()
               : slot;
  };
  if (access.path == AccessPath::DirectProjection)
    return field.setup +
           llvm::formatv("{{ {0} *_Borrow __c2tc_slot = {1}; {2} } ", slot_type,
                         slot_at("(" + place + ")."), body)
               .str();
  auto root = GetUnboxedTypeAsString(access.record);
  if (access.path == AccessPath::FixedArrayElement)
    return llvm::formatv(
               "{{ size_t __c2tc_index = {0}; {1}{2} *_Borrow __c2tc_slot "
               "= {3}; {4} } ",
               index, field.setup, slot_type,
               slot_at("(" + place + ").get_mut(__c2tc_index)->"), body)
        .str();
  if (access.path == AccessPath::CheckedPointer)
    return field.setup +
           WithPointerMutation(
               access.receiver, root, place, index, "__c2tc_record",
               llvm::formatv("{0} *_Borrow __c2tc_slot = {1}; {2}", slot_type,
                             slot_at("__c2tc_record->"), body)
                   .str(),
               access.live_volatile_field);
  return field.setup +
         WithValueMutation(root, place, slot_type,
                           slot_at("__c2tc_guard.deref()->"), body,
                           access.path == AccessPath::StaticObject);
}

std::string Emitter::WithValueMutation(const std::string &root,
                                       const std::string &place,
                                       const std::string &type,
                                       const std::string &slot,
                                       const std::string &body, bool stored) {
  auto text =
      stored
          ? llvm::formatv("Value<{0}> __c2tc_target = {1}; ", root, place).str()
          : std::string();
  text += llvm::formatv(
              "RefMut<{0}> __c2tc_guard = ({1}).deref()->borrow_mut(); "
              "{{ {2} *_Borrow __c2tc_slot = {3}; {4} } "
              "c2tc_discard<RefMut<{5}>>(__c2tc_guard); ",
              root, stored ? "__c2tc_target" : place, type, slot, body, root)
              .str();
  if (stored)
    text +=
        llvm::formatv("c2tc_discard<Value<{0}>>(__c2tc_target); ", root).str();
  return text;
}

std::string Emitter::WriteResult(AccessInfo access,
                                 const std::string &type) const {
  if (!access.result_used)
    return {};
  return CaptureResult(access.place->getType(), type, true, "__c2tc_rhs") +
         "; ";
}

// 调用方负责准备受检访问的位置和右值。
std::string Emitter::UpdateValue(AccessInfo access, const std::string &lhs,
                                 const std::string &rhs,
                                 const std::string &type) {
  auto value_type = access.place->getType();
  if (auto *update = clang::dyn_cast<clang::UnaryOperator>(access.operation)) {
    auto inc = update->isIncrementOp();
    if (value_type.isVolatileQualified() && value_type->isRealType()) {
      if (!access.result_used)
        return llvm::formatv("{0}({1})", inc ? "++" : "--", lhs).str();
      auto scalar = GetUnboxedTypeAsString(value_type.getUnqualifiedType());
      auto next = ConvertScalarCast(
          llvm::formatv("__c2tc_old {0} 1", inc ? "+" : "-").str(),
          value_type.getUnqualifiedType(), value_type);
      return llvm::formatv("({{ {0} __c2tc_old = ({1}); {2} __c2tc_next = {3}; "
                           "({4}) = __c2tc_next; {5}; })",
                           scalar, lhs, scalar, next, lhs,
                           update->isPostfix() ? "__c2tc_old" : "__c2tc_next")
          .str();
    }
    if (!value_type->isBooleanType() && !value_type->isEnumeralType()) {
      support_.RequireHeader(inc ? "inc.th" : "dec.th");
      return llvm::formatv("c2tc_{0}_{1}<{2}>(&_Mut ({3}))",
                           update->isPostfix() ? "postfix" : "prefix",
                           inc ? "inc" : "dec", type, lhs)
          .str();
    }
    auto promoted = value_type->isEnumeralType()
                        ? value_type->castAs<clang::EnumType>()
                              ->getDecl()
                              ->getPromotionType()
                        : names_.context().IntTy;
    auto result = ConvertScalarCast(
        llvm::formatv("{0} {1} 1", ConvertScalarCast(lhs, promoted, value_type),
                      inc ? "+" : "-")
            .str(),
        value_type, promoted);
    if (update->isPostfix() && access.result_used)
      return llvm::formatv(
                 "({{ {0} __c2tc_old = ({1}); ({2}) = {3}; __c2tc_old; })",
                 type, lhs, lhs, result)
          .str();
    return llvm::formatv("(({0}) = {1})", lhs, result).str();
  }
  auto *update = clang::cast<clang::CompoundAssignOperator>(access.operation);
  auto &ctx = names_.context();
  if (!access.result_used && value_type->isRealType() &&
      ctx.hasSameUnqualifiedType(value_type, update->getComputationLHSType()) &&
      ctx.hasSameUnqualifiedType(value_type,
                                 update->getComputationResultType()) &&
      ctx.hasSameUnqualifiedType(value_type, update->getRHS()->getType()))
    return llvm::formatv("({0} {1} ({2}))", lhs, update->getOpcodeStr().str(),
                         rhs)
        .str();
  auto value =
      llvm::formatv(
          "{0} {1} ({2})",
          ConvertScalarCast(lhs, update->getComputationLHSType(), value_type),
          clang::BinaryOperator::getOpcodeStr(
              clang::BinaryOperator::getOpForCompoundAssignment(
                  update->getOpcode()))
              .str(),
          rhs)
          .str();
  return llvm::formatv("(({0}) = {1})", lhs,
                       ConvertScalarCast(std::move(value), value_type,
                                         update->getComputationResultType()))
      .str();
}

llvm::Expected<std::string>
Emitter::Update(AccessInfo access, const std::string &place,
                const std::string &type, const std::string &index,
                const FieldSelection &field, llvm::ArrayRef<SourceEdit> edits) {
  std::string setup;
  std::string rhs;
  const bool pointer_update = access.place->getType()->isPointerType();
  const auto *place_expr = access.place->IgnoreParens();
  const bool bind_native =
      access.path == AccessPath::Direct &&
      (clang::isa<clang::CompoundLiteralExpr>(place_expr) ||
       (clang::isa<clang::ArraySubscriptExpr, clang::MemberExpr>(place_expr) &&
        (clang::isa<clang::CompoundAssignOperator>(access.operation) ||
         access.place->getType()->isBooleanType() ||
         access.place->getType()->isEnumeralType())));
  if (const auto *step =
          clang::dyn_cast<clang::UnaryOperator>(access.operation);
      pointer_update && type.starts_with("Ptr<") && step &&
      step->isIncrementDecrementOp() && access.result_used &&
      access.projection.empty() && !bind_native) {
    auto method = std::string(step->isPostfix() ? "postfix_" : "prefix_") +
                  (step->isIncrementOp() ? "inc" : "dec");
    if (access.path == AccessPath::Direct)
      return llvm::formatv("({0}).{1}()", place, method).str();
    if (access.path == AccessPath::ManagedObject ||
        access.path == AccessPath::StaticObject) {
      support_.RequireHeader("rc.th");
      const bool owned = access.path == AccessPath::StaticObject;
      return llvm::formatv("c2tc_value_{0}{1}<{2}>({3})", method,
                           owned ? "_owned" : "",
                           ConvertPointeeType(access.place->getType()),
                           owned ? place : "&_Const (" + place + ")")
          .str();
    }
  }
  if (auto *compound =
          clang::dyn_cast<clang::CompoundAssignOperator>(access.operation)) {
    auto value = Operand(compound->getRHS(), edits);
    if (!value)
      return value.takeError();
    auto *amount = compound->getRHS();
    rhs = pointer_update
              ? PointerOffset(*amount, std::move(*value),
                              compound->getOpcode() == clang::BO_SubAssign,
                              access.check_step)
              : std::move(*value);
    if (access.path != AccessPath::Direct || bind_native ||
        (pointer_update && (amount->HasSideEffects(names_.context()) ||
                            ReferToCommonVar(access.place, amount)))) {
      setup = llvm::formatv("{0} __c2tc_rhs = {1}; ",
                            pointer_update
                                ? "ptrdiff_t"
                                : GetUnboxedTypeAsString(amount->getType()),
                            rhs)
                  .str();
      rhs = "__c2tc_rhs";
    }
  }
  if (pointer_update && type.starts_with("Ptr<") && !access.result_used &&
      access.projection.empty() && !bind_native &&
      (access.path == AccessPath::ManagedObject ||
       access.path == AccessPath::StaticObject)) {
    support_.RequireHeader("rc.th");
    auto delta = rhs;
    if (const auto *step =
            clang::dyn_cast<clang::UnaryOperator>(access.operation))
      delta = step->isIncrementOp() ? "1" : "-1";
    const bool owned = access.path == AccessPath::StaticObject;
    auto call = llvm::formatv("c2tc_value_ptr_advance{0}<{1}>({2}, {3})",
                              owned ? "_owned" : "",
                              ConvertPointeeType(access.place->getType()),
                              owned ? place : "&_Const (" + place + ")", delta)
                    .str();
    if (setup.empty())
      return access.standalone ? call + ";" : call;
    return ScopedAccess(access, setup + call + ";", type);
  }
  if (bind_native) {
    auto slot = llvm::formatv("{0}{1} *_Borrow __c2tc_slot = &_Mut ({2}); ",
                              setup, type, place)
                    .str();
    if (pointer_update)
      return ScopedAccess(
          access, slot + PointerMutation(access, "*__c2tc_slot", rhs, type),
          type);
    return "({ " + slot + UpdateValue(access, "*__c2tc_slot", rhs, type) +
           "; })";
  }
  if (access.path == AccessPath::Direct && pointer_update) {
    auto update = PointerMutation(access, place, rhs, type);
    if (!access.result_used && setup.empty()) {
      if (!access.standalone)
        update.pop_back();
      return update;
    }
    return ScopedAccess(access, setup + update, type);
  }
  if (access.path == AccessPath::Direct)
    return UpdateValue(access, place, rhs, type);
  support_.RequireHeader("rc.th");
  auto compute = pointer_update
                     ? PointerMutation(access, "*__c2tc_slot", rhs, type)
                     : (access.result_used ? "__c2tc_result = " : "") +
                           UpdateValue(access, "*__c2tc_slot", rhs, type) + ";";
  return ScopedAccess(
      access,
      setup + WithPositionMutation(access, place, type, index, field, compute),
      type);
}

std::string Emitter::PointerMutation(AccessInfo access,
                                     const std::string &place,
                                     const std::string &delta,
                                     const std::string &type) {
  auto receiver = "(" + place + ")";
  auto result = [&](const std::string &value) {
    return llvm::formatv("c2tc_option_insert<{0}>(&_Mut __c2tc_result, {1});",
                         type, value)
        .str();
  };
  if (const auto *op =
          clang::dyn_cast<clang::UnaryOperator>(access.operation)) {
    if (!access.result_used)
      return llvm::formatv("{0}.advance({1});", receiver,
                           op->isIncrementOp() ? 1 : -1)
          .str();
    return result(llvm::formatv("{0}.{1}_{2}()", receiver,
                                op->isPostfix() ? "postfix" : "prefix",
                                op->isIncrementOp() ? "inc" : "dec")
                      .str());
  }
  auto update = llvm::formatv("{0}.advance({1});", receiver, delta).str();
  if (access.result_used)
    update += " " + result(receiver + ".clone()");
  return update;
}
} // namespace cpp2rust::converter2::emit
