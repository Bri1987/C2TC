#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Support/Error.h>

#include <variant>
#include <vector>

#include "converter2/models/boxed_vars.h"
#include "converter2/rules/matcher.h"
#include "converter2/translation_rule.h"
#include "protocols/plan.h"

namespace cpp2rust::converter2 {
class RuleRegistry;

// 值和存储分别记录。例如被取址的 int *p：
// 值为 CheckedPointer，存储为 Managed，对应 Value<Ptr<int>>。
enum class ValueRepresentation {
  Native,
  FunctionPointer,
  VaList,
  CheckedPointer,
  MappedPointer,
  FixedArray,
  OwnedRecord
};
enum class ObjectStorage { Direct, Managed, ThreadLocal, Static };
using TypeFacts = llvm::DenseMap<clang::QualType, ValueRepresentation>;

inline bool IsCheckedHandle(ValueRepresentation value) {
  return value == ValueRepresentation::CheckedPointer ||
         value == ValueRepresentation::MappedPointer ||
         value == ValueRepresentation::VaList;
}

struct ObjectInfo {
  const clang::VarDecl *decl;
  // 参数的 statement 为 nullptr。
  // 多个变量可共用一条声明，不能分别覆盖同一段类型文字。
  const clang::DeclStmt *statement;
  ObjectStorage storage;
  // 指向这个声明的实际使用点；同名变量仍按 VarDecl 区分。
  std::vector<const clang::DeclRefExpr *> uses;
  const clang::SwitchStmt *hoist = nullptr;
  bool native_array = false;

  bool OwnsStorage(ValueRepresentation value) const {
    return storage == ObjectStorage::Managed ||
           (storage == ObjectStorage::Direct &&
            (IsCheckedHandle(value) ||
             value == ValueRepresentation::OwnedRecord ||
             (value == ValueRepresentation::FixedArray && !native_array)));
  }
};

enum class AccessKind {
  Read,
  IsNull, // Read a pointer field as a bool without producing an owned handle.
  Write,
  ReadWrite,
  Address,
  Decay,
  Move,
  Borrow
};
enum class AccessPath {
  Direct,
  ManagedObject,
  StaticObject,
  CompoundLiteral,
  StringLiteral,
  FixedArrayElement,
  DirectProjection,
  TemporaryRecord,
  TemporaryObject,
  UnionValue,
  IndirectPointerRead,
  CheckedPointer
};
enum class AccessReceiver { Temporary, Local, Slot, StaticSlot };
enum class FieldAccessKind { None, Read, Write };

inline bool IsPointerSlot(AccessReceiver receiver) {
  return receiver == AccessReceiver::Slot ||
         receiver == AccessReceiver::StaticSlot;
}

using ProjectionStep =
    std::variant<const clang::FieldDecl *, const clang::ArraySubscriptExpr *>;

// 一处需要改写的访问。operation 是整个操作，place 是被访问的位置。
// 例如 *p = x：operation 指向赋值，place 指向 *p；p 和 x 的读取另有各自记录。
struct AccessInfo {
  const clang::Expr *operation;
  const clang::Expr *place;
  AccessKind kind;
  AccessPath path;
  // x++ 的结果是否被外层使用。保留这个区别，后续才能选择正确的更新及返回方式。
  bool result_used;
  AccessReceiver receiver = AccessReceiver::Temporary;
  const clang::Expr *base = nullptr;
  const clang::Expr *index = nullptr;
  const clang::VarDecl *row_pointer = nullptr;
  const clang::Expr *row_index = nullptr;
  const TranslationRule::ExprRule *place_rule = nullptr;
  bool check_index = false;
  bool check_step = false;
  bool standalone = false;
  clang::QualType record;
  llvm::SmallVector<ProjectionStep, 3> projection;
  bool has_projected_index = false;
  const clang::FieldDecl *union_member = nullptr;
  const clang::UnaryOperator *pointer_step = nullptr;
  bool follow_pointer_field = false;
  bool live_volatile_field = false;
  bool bit_field = false;

  bool FieldHelperTypeIsVisible(const TypeFacts &types) const {
    // Helpers precede the function. Native local records may use local typedefs
    // or enums.
    const auto *decl = record->getAsRecordDecl();
    return !decl || !decl->getParentFunctionOrMethod() ||
           types.lookup(record.getCanonicalType()) ==
               ValueRepresentation::OwnedRecord;
  }

  bool WritesIntegerField() const {
    auto type = place->getType();
    return type->isIntegerType() && !type->isEnumeralType();
  }

  FieldAccessKind ClassifyFieldAccess(const TypeFacts &types) const {
    if (live_volatile_field || bit_field || union_member ||
        projection.empty() || has_projected_index ||
        path == AccessPath::FixedArrayElement ||
        path == AccessPath::DirectProjection ||
        !FieldHelperTypeIsVisible(types))
      return FieldAccessKind::None;

    const auto type = place->getType();
    const auto value = types.lookup(type);
    if (kind == AccessKind::Read || kind == AccessKind::IsNull) {
      if (path == AccessPath::ManagedObject &&
          (value == ValueRepresentation::Native ||
           type->isFunctionPointerType()))
        return FieldAccessKind::None;
      return FieldAccessKind::Read;
    }

    // Only integer fields support indexed writes. Owning records, mapped
    // handles and function pointers need their own cleanup or copy paths.
    if (kind != AccessKind::Write || path != AccessPath::CheckedPointer ||
        type.hasQualifiers() || (index && !WritesIntegerField()))
      return FieldAccessKind::None;
    if (value == ValueRepresentation::CheckedPointer ||
        (value == ValueRepresentation::Native &&
         (type->isArithmeticType() || type->isEnumeralType() ||
          type->isRecordType())))
      return FieldAccessKind::Write;
    return FieldAccessKind::None;
  }
};

struct ConversionInfo {
  const clang::CastExpr *operation;
  AccessReceiver receiver = AccessReceiver::Temporary;
  bool source_byte_repr = false;
  bool target_byte_repr = false;
  bool fgets_reader = false;
};

// 同一对类型共用转换函数；槽位视图和变参都登记在这里，叶类型的布局也由此收集。
struct PointerValueConversionInfo {
  clang::QualType from, to;
  bool source_byte_repr, target_byte_repr;
};
inline bool IsPointerSlotValue(clang::QualType type) {
  return type->isPointerType() && !type->isFunctionPointerType() &&
         !type.hasQualifiers() && !type->getPointeeType().isVolatileQualified();
}

struct MappedExpression {
  const clang::Expr *operation;
  const TranslationRule::ExprRule *rule;
  bool result_used;
  const clang::Expr *typed_free_argument = nullptr;
  const clang::FunctionDecl *function_value = nullptr;
  std::vector<const clang::DeclRefExpr *> borrowed_arguments = {};
  std::vector<const clang::DeclRefExpr *> array_arguments = {};
  const clang::Expr *zero_destination = nullptr;

  static const clang::Expr *Argument(const clang::Expr *expr);
  llvm::ArrayRef<const clang::Expr *> Arguments() const {
    if (const auto *call = clang::dyn_cast<clang::CallExpr>(operation))
      return {call->getArgs(), call->getNumArgs()};
    return {};
  }
};

struct CTypeTest {
  const clang::Expr *operation;
  const clang::Expr *index;
  unsigned mask;
};

struct FormatCall {
  const clang::CallExpr *operation;
  protocols::NativeFormat format;
  bool result_used;
  const clang::Expr *callee = nullptr;
};

struct BoundaryUse {
  const clang::Expr *operation;
  const clang::FunctionDecl *function;
  protocols::FunctionRoles roles;
  const protocols::ContractTable *contracts;
};

struct FunctionCall {
  const clang::CallExpr *operation;
  const clang::Expr *callee;
  bool indirect;
  std::optional<unsigned> fixed_count;
  bool result_used;
};

enum class VaOperationKind { Start, Copy, End, Arg };

struct VaOperation {
  AccessInfo cursor;
  VaOperationKind kind;
  const clang::Expr *source = nullptr;
};

struct FunctionValue {
  const clang::Expr *operation;
  const clang::Expr *pointer;
  llvm::StringRef wrapper;
  unsigned format_index = 0;
};

struct DiscardValue {
  const clang::Expr *expression;
  bool evaluate;
};

struct PointerTest {
  const clang::Expr *operation;
  const clang::Expr *left;
  const clang::Expr *right;
  AccessReceiver left_receiver;
  AccessReceiver right_receiver;
  bool negate;
  bool field_is_null = false; // The left access already produces the null test.
};

struct PointerMath {
  const clang::BinaryOperator *operation;
  AccessReceiver left;
  AccessReceiver right;
  bool check_step;
};

struct StatementExpression {
  const clang::StmtExpr *operation;
  const clang::Expr *value;
};

struct TemporaryObject {
  const clang::Expr *value;
  const clang::Expr *full_expression;
  bool result_used;
};

struct VariableArraySize {
  const clang::UnaryExprOrTypeTraitExpr *operation;
  bool managed;
  const clang::VarDecl *row_pointer = nullptr;
};

struct NativeIndex {
  const clang::ArraySubscriptExpr *place;
  const clang::Expr *array;
  uint64_t length;
  bool write;
};

struct StaticLocal {
  const clang::VarDecl *decl;
  uint64_t bits;
};

struct LiteralStorage {
  const clang::CompoundLiteralExpr *literal;
  const clang::Stmt *scope;
};

struct ExpressionChanges {
  // 收集顺序不是求值顺序；后续仍要依据原 AST 安排执行与清理。
  std::vector<AccessInfo> accesses;
  // 指针空值和限定符转换等需要改变表示的 cast，仍使用原 CastExpr 描述转换关系。
  std::vector<ConversionInfo> conversions;
  std::vector<PointerValueConversionInfo> pointer_values;
  std::vector<MappedExpression> mapped;
  std::vector<FormatCall> format_calls;
  std::vector<CTypeTest> ctype_tests;
  std::vector<BoundaryUse> boundary_uses;
  std::vector<FunctionCall> function_calls;
  std::vector<VaOperation> va_operations;
  std::vector<FunctionValue> function_values;
  std::vector<PointerTest> pointer_tests;
  std::vector<PointerMath> pointer_math;
  std::vector<DiscardValue> discarded;
  std::vector<const clang::GenericSelectionExpr *> selections;
  std::vector<const clang::Expr *> constants;
  std::vector<const clang::InitListExpr *> initializers;
  std::vector<const clang::CompoundLiteralExpr *> owned_literals;
  std::vector<const clang::CompoundLiteralExpr *> static_literals;
  std::vector<const clang::BinaryOperator *> comma_values;
  std::vector<StatementExpression> statement_expressions;
  std::vector<TemporaryObject> temporary_objects;
  std::vector<NativeIndex> native_indices;
  std::vector<VariableArraySize> variable_array_sizes;
};

// 只保存声明事实和必须改变的操作。AST 指针随 TU 一起失效。
struct FunctionAnalysis {
  const clang::FunctionDecl *function = nullptr;
  std::vector<ObjectInfo> objects;
  std::vector<StaticLocal> static_locals;
  std::vector<const clang::VarDecl *> forward_globals;
  std::vector<const clang::DeclRefExpr *> cached_global_uses;
  std::vector<LiteralStorage> literal_slots;
  ExpressionChanges expressions;
  std::vector<const clang::Stmt *> unreachable_branches;
  std::vector<const clang::ReturnStmt *> returns;
  std::vector<const clang::SwitchStmt *> switches;
  std::vector<const clang::GotoStmt *> jumps;
  std::vector<const clang::ContinueStmt *> continues;
  bool lower_jumps = false;
  bool owns_varargs = false;

  // Keep indices rather than pointers while the object vector grows.
  void AddObject(ObjectInfo object);
  ObjectInfo *FindObject(const clang::VarDecl *decl);
  const ObjectInfo *FindObject(const clang::VarDecl *decl) const;

private:
  llvm::DenseMap<const clang::VarDecl *, size_t> object_indices_;
};

struct FunctionInfo {
  const clang::FunctionDecl *definition;
  bool native_boundary = false;
};

struct GlobalObject {
  const clang::VarDecl *definition;
  ExpressionChanges initializer;
  bool publish_initial = true;
};

using GlobalObjects = llvm::DenseMap<const clang::VarDecl *, GlobalObject>;

struct UnitAnalysis {
  clang::FileID input;
  TypeFacts types;
  GlobalObjects globals;
  llvm::DenseMap<const clang::FunctionDecl *, FunctionInfo> functions;
  std::vector<FunctionAnalysis> bodies;
  llvm::DenseMap<const clang::Type *, unsigned> native_format_types;
};

class Analysis {
public:
  // 直接复用 BoxedVars，每个 TU 建立一次。
  // 规则、模型和 AST 都从同一个 RuleRegistry 取得。
  explicit Analysis(const RuleRegistry &rules);

  llvm::Expected<UnitAnalysis> AnalyzeUnit(clang::FileID input) const;

  // 分析函数的参数、局部对象和使用点。未接入的语法或类型返回带源位置的错误，
  // 不返回半份结果；没有变化也不等于已验证目标语法、宏环境和作用域清理。
  llvm::Expected<FunctionAnalysis>
  Analyze(const clang::FunctionDecl &function) const;

private:
  const RuleRegistry &rules_;
  BoxedVars boxed_;
};
} // namespace cpp2rust::converter2
