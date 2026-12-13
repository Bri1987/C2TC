#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseSet.h>

#include <variant>

#include "converter2/analysis.h"

namespace cpp2rust::converter2 {
class Source;
struct SharedHeaderUses;

struct Signature {
  const clang::FunctionDecl *decl;
  bool native_boundary = false;
  bool rebuild_declarator = false;
  bool relax_inline = false;
  const FunctionAnalysis *body = nullptr;
};

struct ObjectDeclarations {
  std::vector<const ObjectInfo *> objects;
  bool initialize_only = false;
};

struct GlobalDeclaration {
  const clang::VarDecl *decl;
  const GlobalObject *definition;
};

struct GlobalDeclarations {
  std::vector<GlobalDeclaration> declarations;
};

struct ReturnValue {
  const clang::ReturnStmt *statement;
  bool wrap;
};

struct DeducedType {
  clang::QualType type;
};

struct PointerTypedefs {
  std::vector<const clang::TypedefDecl *> declarations;
};

struct RecordFields {
  std::vector<const clang::FieldDecl *> declarations;
};

struct NestedCaseTransfer {
  unsigned selection;
  unsigned branch;
  std::optional<unsigned> next_scope;
  const clang::LabelDecl *goto_target = nullptr;
};

struct ScopeStorage {
  std::optional<unsigned> case_entry;
  std::optional<unsigned> goto_resume;
  std::vector<NestedCaseTransfer> case_transfers;
  bool block_preamble = false;
  bool owns_varargs = false;
  bool owns_jump = false;
  bool owns_nested_jump = false;
  bool owns_switch_continue = false;
  const clang::Expr *selector = nullptr;
  std::vector<const clang::ParmVarDecl *> managed, rows;
  std::vector<const clang::CompoundLiteralExpr *> literals;
  std::vector<const ObjectInfo *> hoisted;
  std::vector<const clang::VarDecl *> global_caches;
};

struct TemporaryStorage {
  const clang::Expr *expression;
  std::vector<const clang::Expr *> values;
  bool result_used;
};

struct AssignmentSequence {
  std::vector<const clang::Expr *> operations;
};

struct JumpArmEntry {
  unsigned id;
  const clang::LabelDecl *target;
};

struct JumpArm {
  clang::CharSourceRange body;
  std::vector<JumpArmEntry> entries;
  std::vector<unsigned> labels;
  std::vector<const clang::SwitchCase *> cases;
};

struct JumpRegion {
  std::vector<JumpArm> arms;
  std::vector<const ObjectInfo *> hoisted;
  bool exits_with_break = false;
  bool exits_with_continue = false;
  const clang::SwitchStmt *selection = nullptr;
  unsigned id = 0;
};

struct NestedCaseLabel {
  unsigned selection;
  unsigned branch;
  bool reset_resume;
};

struct NestedCaseSwitch {
  const clang::SwitchStmt *selection;
  unsigned id;
  std::vector<std::optional<unsigned>> entries;
};

struct RoutedGoto {
  unsigned resume;
  unsigned branch;
  std::optional<unsigned> entry;
  const clang::LabelDecl *target;
  std::vector<const ObjectInfo *> drops;
};

struct JumpTo {
  unsigned label;
  bool nested;
};

struct JumpExit {
  bool is_break;
  unsigned region;
};

struct JumpPropagation {
  bool jump = false;
  std::optional<unsigned> control;
};

struct StatementResult {
  const clang::Expr *value;
};

struct ArrayExtent {
  uint64_t length;
};

struct SourceConstant {
  const clang::Expr *value;
  const clang::EnumConstantDecl *enumerator = nullptr;
};

struct ByteCopyLoop {
  const clang::Expr *target;
  const clang::Expr *source;
  const clang::Expr *length;
};

struct RecordDefinition {
  const clang::RecordDecl *decl;
  bool owned;
  bool layout;
  bool byte_repr;
  bool variadic;
  bool embedded = false;
  const clang::FunctionDecl *enclosing_function = nullptr;
  bool nested = false;
};

enum class EmptyStatement { Block, Semicolon };
enum class SwitchContinue { Request, Propagate, Resume };
enum class ReturnTail { Zero, Missing };

using Change = std::variant<
    AccessInfo, ConversionInfo, const MappedExpression *, FormatCall, CTypeTest,
    const BoundaryUse *, FunctionCall, VaOperation, FunctionValue, PointerTest,
    PointerMath, DiscardValue, const clang::GenericSelectionExpr *,
    SourceConstant, ByteCopyLoop, const clang::InitListExpr *,
    const clang::CompoundLiteralExpr *, const clang::NamedDecl *,
    const clang::EnumDecl *, RecordDefinition, Signature,
    std::vector<Signature>, ObjectDeclarations, GlobalDeclarations, ReturnValue,
    DeducedType, PointerTypedefs, RecordFields, ScopeStorage, JumpRegion,
    JumpTo, JumpExit, JumpPropagation, NestedCaseSwitch, NestedCaseLabel,
    RoutedGoto, const clang::BinaryOperator *, StatementExpression,
    StatementResult, NativeIndex, ArrayExtent, VariableArraySize,
    TemporaryStorage, AssignmentSequence, EmptyStatement,
    const clang::ForStmt *, clang::QualType, ReturnTail, SwitchContinue>;

struct Rewrite {
  clang::CharSourceRange range;
  Change change;
  std::vector<Rewrite> children;
};

struct UnitPlan {
  std::vector<Rewrite> edits;
  llvm::DenseSet<const clang::VarDecl *> hoisted;
  llvm::DenseSet<const clang::RecordDecl *> byte_records;
  llvm::DenseSet<const clang::DeclRefExpr *> cached_global_uses;
};

llvm::Expected<UnitPlan> BuildUnitPlan(const UnitAnalysis &unit,
                                       const Source &source,
                                       clang::ASTContext &context,
                                       SharedHeaderUses *shared);

} // namespace cpp2rust::converter2
