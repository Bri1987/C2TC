#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "converter2/plan.h"
#include "converter2/printer.h"
#include "converter2/source.h"
#include "converter2/trustc_files.h"

namespace cpp2rust::rule_call {
struct RuleBinding;
}

namespace cpp2rust::converter2::emit {
struct PrivatePointerReprs {
  struct Provider {
    std::string declaration;
    std::string definition;
  };
  std::map<unsigned, std::filesystem::path> source_files;
  std::map<std::filesystem::path, std::set<std::filesystem::path>>
      including_files;
  std::map<std::filesystem::path, std::map<std::string, Provider>> providers;
};

// Collects the declarations needed by one output file. The registry of
// already emitted guards is shared across all files in a directory conversion.
class SupportCollector {
public:
  void UseSharedDefinitions(std::set<std::string> &definitions, bool included);
  void RequireHeader(std::string_view header);
  void RequireByteSize(uint64_t size);
  void RequireOpaqueType(std::string type);
  void AddFunctionTypeForward(std::string declaration);
  void AddFunctionTypedef(std::string definition);
  void AddPrivateReprDeclaration(std::string declaration);
  bool HasRuleFunctionWrapper(const std::string &name) const;
  void AddRuleFunctionWrapper(std::string name, std::string definition);
  std::string DefineOnce(const std::string &name, std::string definition) const;
  std::string RenderPreamble() const;

private:
  std::set<std::string_view> headers_;
  std::set<uint64_t> byte_sizes_;
  std::set<std::string> opaque_types_;
  std::set<std::string> function_type_forwards_;
  std::vector<std::string> function_typedefs_;
  std::map<std::string, std::string> rule_function_wrappers_;
  std::set<std::string> private_repr_declarations_;
  std::set<std::string> *shared_support_ = nullptr;
  bool included_ = false;
};

class Emitter {
public:
  Emitter(const Source &source, const RuleRegistry &rules, Names &names,
          const UnitAnalysis &unit, const UnitPlan &plan);
  llvm::Expected<std::string> Run(clang::FileID input,
                                  llvm::ArrayRef<Rewrite> roots);
  llvm::Expected<std::string>
  RunFile(const std::filesystem::path &path, llvm::ArrayRef<FilePart> parts,
          clang::FileID input, llvm::ArrayRef<Rewrite> roots,
          std::set<std::string> &shared_support, bool included,
          PrivatePointerReprs *private_reprs);

private:
  struct FieldSelection {
    std::string setup;
    std::string path;
    std::string last_index;
    bool element = false;

    std::string Slot(const std::string &base, bool write) const {
      auto value = base + path;
      return element ? value : (write ? "&_Mut " : "&_Const ") + value;
    }
  };

  struct RuleArgument {
    clang::QualType type;
    std::string value;
  };

  // Source edits, declarations and control flow.
  llvm::Expected<std::vector<SourceEdit>>
  RenderEdits(llvm::ArrayRef<Rewrite> roots);
  llvm::Expected<std::string> Render(const Rewrite &rewrite);
  llvm::Expected<std::string> Operand(const clang::Expr *expr,
                                      llvm::ArrayRef<SourceEdit> edits) const;
  llvm::Expected<std::string> Compose(clang::CharSourceRange range,
                                      llvm::ArrayRef<SourceEdit> edits) const;
  llvm::Expected<std::string> Render(const std::vector<Signature> &signatures,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(Signature signature,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string GlobalGetter(std::string_view name);
  std::string GlobalCache(const clang::VarDecl *decl);
  std::string StaticKey(const clang::VarDecl *decl);
  llvm::Expected<std::string> Render(SwitchContinue, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(EmptyStatement, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(ReturnTail tail, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(const JumpRegion &region,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  static std::string CaseLabel(unsigned selection, unsigned branch);
  static std::string CaseScopeLabel(unsigned scope);
  static std::string CaseResumeName(unsigned selection);
  llvm::Expected<std::string> Render(NestedCaseLabel label,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(NestedCaseSwitch dispatch,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(RoutedGoto jump, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(JumpTo jump, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(JumpExit exit, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(JumpPropagation change,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string StaticFunction(std::string_view operation, clang::QualType type);
  std::string StaticAddress(clang::QualType type, std::string_view owner);
  std::string StaticOwner(const clang::Expr *place);
  llvm::Expected<std::string>
  ConvertVarDeclInitializer(const clang::VarDecl *decl, const std::string &type,
                            llvm::ArrayRef<SourceEdit> edits,
                            bool native_array = false);
  llvm::Expected<std::string>
  NativeArrayInitializer(clang::QualType type, const clang::Expr *init,
                         llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string>
  EmitFixedArrayInitializer(clang::QualType type, const clang::Expr *init,
                            llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> BuildFixedArray(clang::QualType element_type,
                                              const std::string &element,
                                              uint64_t length,
                                              const clang::Expr *init,
                                              llvm::ArrayRef<SourceEdit> edits);
  void AlignArrayInitializer(const clang::VarDecl &decl, std::string &initial);
  std::string GlobalVisibility(const clang::VarDecl &decl);
  std::string EmitGlobalGetterDecl(const clang::VarDecl *decl,
                                   const std::string &type);
  std::string DefineStaticOwner(std::string_view name, clang::QualType source,
                                std::string_view first, std::string_view finish,
                                bool internal);
  std::string DefineStatic(std::string_view name, clang::QualType source,
                           std::string_view initial, bool internal);
  llvm::Expected<std::string> Render(const GlobalDeclarations &group,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const ObjectDeclarations &group,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string ObjectDefinition(const ObjectInfo &object, std::string type,
                               std::string initial, std::string name = {});
  llvm::Expected<std::string>
  EmitHoistedDecls(llvm::ArrayRef<const ObjectInfo *> objects,
                   bool keep_array_extent = false);
  llvm::Expected<std::string> Render(ReturnValue result, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const ScopeStorage &storage,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string>
  SwitchWithCapturedSelector(clang::CharSourceRange range,
                             const clang::Expr &selector,
                             llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const clang::ForStmt *loop,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);

  // File preamble and shared declarations.
  std::optional<std::filesystem::path>
  PrivatePointeeOwner(clang::QualType pointee);
  llvm::Expected<std::string>
  BoundaryDefinitions(llvm::ArrayRef<BoundaryUse> uses);
  llvm::Expected<std::string>
  GetRuleFunctionRefName(const MappedExpression &use);

  // Type spelling, function signatures and byte representations.
  std::string GetUnboxedTypeAsString(clang::QualType type);
  std::string ConvertPointeeType(clang::QualType type);
  void ForwardSignatureType(clang::QualType type);
  std::string ConvertFunctionPointerType(clang::QualType type);
  bool OwnedRecord(clang::QualType type) const;
  bool OwnsValue(clang::QualType type) const;
  bool RequiresBorrowedFunctionCopy(clang::QualType type) const;
  std::string EnumName(const clang::EnumDecl *decl);
  std::string Name(const clang::NamedDecl *decl);
  llvm::Expected<std::string> Render(const clang::NamedDecl *decl,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit>);
  std::string FunctionDeclarator(const Signature &signature);
  llvm::Expected<std::string> Render(const clang::EnumDecl *decl,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string PointerReprProvider(clang::QualType pointee,
                                  const std::string &element,
                                  std::string direct);
  std::string GetByteReprProvider(clang::QualType type,
                                  std::string stored_type = {});
  std::string ByteRepr(clang::QualType type);
  std::string BorrowByteRepr(const std::string &repr);
  std::string LayoutType(const clang::RecordDecl &record);
  std::string RecordReprName(const clang::RecordDecl &record);
  std::string GetDefaultAsString(clang::QualType type, const std::string &name);
  std::string ParameterName(const clang::ParmVarDecl *param) const;
  std::string VariadicPackType();
  std::string ParameterText(const clang::ParmVarDecl *decl, bool managed);
  llvm::Expected<std::string> Render(CTypeTest test, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(DeducedType deduced,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(clang::QualType type,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(const PointerTypedefs &group,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(ArrayExtent extent, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  std::string ArrayElementType(clang::QualType type);
  bool HasAggregateByteRepr(clang::QualType type) const;

  // Record layout and field projections.
  std::string FieldPath(const AccessInfo &access);
  bool HasFieldName(const clang::FieldDecl &field) const;
  llvm::Expected<FieldSelection> SelectField(AccessInfo access,
                                             llvm::ArrayRef<SourceEdit> edits);
  std::string FieldHelper(const AccessInfo &access);
  llvm::Expected<std::string> Render(RecordDefinition record,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string VariadicRecord(const clang::RecordDecl &decl, bool has_alias);
  std::string DeclareByteRepr(const clang::RecordDecl &decl, bool owned);
  uint64_t FieldOffset(const clang::FieldDecl &field) const;
  uint64_t FieldOffset(const AccessInfo &access) const;
  clang::QualType GetFixedFieldType(const clang::FieldDecl &field) const;
  std::string NativeRecordLayout(const clang::RecordDecl &record);
  llvm::Expected<std::string> ConvertFieldInit(clang::QualType type,
                                               const clang::Expr *init,
                                               llvm::ArrayRef<SourceEdit> edits,
                                               bool native_storage = false);
  llvm::Expected<std::string> Render(const RecordFields &group,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);

  // Expressions, calls and pointer access.
  std::string ReadValue(const std::string &type, const std::string &value);
  std::string WriteValue(const std::string &type, const std::string &target,
                         const std::string &value);
  std::string BoxValue(clang::QualType source_type, const std::string &type,
                       const std::string &value);
  std::string ConvertScalarCast(std::string value, clang::QualType to,
                                clang::QualType from);
  std::string LiteralName(const clang::CompoundLiteralExpr *literal) const;
  llvm::Expected<std::string> Render(DiscardValue discard,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const AssignmentSequence &sequence,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(ByteCopyLoop copy, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(PointerTest test, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string CopyPointer(std::string value, const std::string &type,
                          AccessReceiver receiver);
  std::string CopyPointer(std::string value, clang::QualType type,
                          AccessReceiver receiver);
  llvm::Expected<std::string> Render(PointerMath math, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(ConversionInfo conversion,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string PointerValueConversion(clang::QualType from, clang::QualType to);
  static std::string FormatAnyCast(bool erase, std::string_view element,
                                   std::string_view pointer,
                                   std::string_view repr,
                                   bool borrowed = false);
  std::string PrivatePointerCast(clang::QualType pointee, std::string element,
                                 const std::filesystem::path &owner, bool erase,
                                 std::string value);
  std::string BuildPointerCastCall(clang::QualType from, clang::QualType to,
                                   AccessReceiver receiver, std::string value);
  llvm::Expected<std::string> Render(const BoundaryUse *call,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  std::string ConvertVariadicArg(clang::QualType type, std::string value);
  llvm::Expected<std::string>
  EmitVariadicPack(llvm::ArrayRef<const clang::Expr *> args,
                   llvm::ArrayRef<SourceEdit> edits);
  std::string BindIndirectCallee(clang::QualType type, std::string_view value);
  llvm::Expected<std::string> Render(FunctionCall call, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string ReadVariadicArgument(clang::QualType type,
                                   const std::string &name,
                                   const std::string &cursor, bool managed);
  llvm::Expected<std::string> Render(const VaOperation &op,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(FunctionValue value,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(FormatCall call, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string
  WrapRuleBindings(std::string text,
                   const std::vector<rule_call::RuleBinding> &bindings);
  std::string ConvertRuleResult(std::string value, clang::QualType type,
                                const TranslationRule::ExprRule &rule);
  llvm::Expected<std::string>
  ConvertIRFragment(llvm::ArrayRef<TranslationRule::BodyFragment> fragments,
                    llvm::ArrayRef<RuleArgument> arguments, bool bound);
  llvm::Expected<std::string>
  RenderArrayBorrow(const MappedExpression &call,
                    llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const MappedExpression *call,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  void BindVaView(std::vector<rule_call::RuleBinding> &bindings);
  llvm::Expected<std::string> Render(const clang::GenericSelectionExpr *expr,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  static std::string LiteralSpelling(const clang::StringLiteral &literal);
  std::string RenderLiteralPointer(const std::string &literal);
  llvm::Expected<std::string> Render(VariableArraySize size,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(SourceConstant constant,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit>);
  llvm::Expected<std::string> Render(const clang::InitListExpr *init,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(const clang::CompoundLiteralExpr *literal,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(NativeIndex index, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string>
  CompoundInitialValue(const clang::CompoundLiteralExpr *literal,
                       const std::string &type,
                       llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string>
  CompoundPointer(const clang::CompoundLiteralExpr *literal,
                  llvm::ArrayRef<SourceEdit> edits, bool decay);
  std::string DecayPointer(clang::QualType type, const std::string &pointer);
  llvm::Expected<std::pair<std::string, std::string>>
  AccessOperands(const AccessInfo &access, llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(AccessInfo access, clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> RenderAccess(AccessInfo access,
                                           llvm::ArrayRef<SourceEdit> edits);
  std::string PointerCopyResult(const std::string &type, std::string copy);
  std::string ReadBorrowedFunction(AccessInfo access, std::string place,
                                   const std::string &index,
                                   const std::string &type);
  std::string UnionMemberPointer(const AccessInfo &access, clang::QualType type,
                                 std::string place, const std::string &index);
  std::string ConvertFieldPointer(const AccessInfo &access,
                                  clang::QualType type, bool elements,
                                  std::string place, const std::string &index);
  std::string IndexedRecordPointer(AccessReceiver receiver,
                                   const std::string &record, std::string place,
                                   const std::string &index);
  std::string ReadVolatileField(clang::QualType type, const std::string &name,
                                const std::string &position);
  std::string ReadField(const AccessInfo &access, std::string place,
                        const std::string &index, FieldSelection field);
  std::string PointerOffset(const clang::Expr &expr, std::string value,
                            bool negate, bool check);
  std::string OffsetPointer(const std::string &pointer, const std::string &type,
                            const std::string &index);
  std::string WithPointerSlot(AccessReceiver receiver, const std::string &type,
                              const std::string &place, std::string body);
  std::string WithPointerMutation(AccessReceiver receiver,
                                  const std::string &type,
                                  const std::string &place,
                                  const std::string &index,
                                  const std::string &name,
                                  const std::string &body, bool live = false);
  std::string ScopedAccess(AccessInfo access, std::string body,
                           const std::string &type);
  std::string ScopedWrite(AccessInfo access, std::string initial,
                          std::string body, const std::string &type);
  std::string ScopedResult(const std::string &block, const std::string &type,
                           clang::QualType source_type, bool used);
  std::string TemporaryName(const clang::Expr *value);
  llvm::Expected<std::string> Render(const TemporaryStorage &storage,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string CaptureResult(clang::QualType source_type,
                            const std::string &type, bool used,
                            std::string expression) const;
  llvm::Expected<std::string> Render(const clang::BinaryOperator *comma,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(StatementExpression expr,
                                     clang::CharSourceRange,
                                     llvm::ArrayRef<SourceEdit> edits);
  llvm::Expected<std::string> Render(StatementResult result,
                                     clang::CharSourceRange range,
                                     llvm::ArrayRef<SourceEdit> edits);
  std::string Write(AccessInfo access, const std::string &place,
                    std::string rhs, const std::string &type, bool effects,
                    const std::string &index, const FieldSelection &field);
  std::string WriteProjection(AccessInfo access, const std::string &place,
                              const std::string &type, const std::string &index,
                              const FieldSelection &field, std::string rhs);
  llvm::Expected<std::string> WriteBitField(AccessInfo access,
                                            const std::string &place,
                                            const std::string &index,
                                            const FieldSelection &field,
                                            llvm::ArrayRef<SourceEdit> edits);
  std::string WithPositionMutation(AccessInfo access, const std::string &place,
                                   const std::string &type,
                                   const std::string &index,
                                   const FieldSelection &field,
                                   const std::string &body);
  std::string WriteBorrowedFunctionPointer(AccessInfo access,
                                           const std::string &place,
                                           const std::string &type,
                                           const std::string &index,
                                           std::string setup);
  std::string WithArrayElement(AccessInfo access, const std::string &place,
                               const std::string &type,
                               const std::string &index, std::string body);
  std::string WithField(AccessInfo access, const std::string &place,
                        const std::string &type, const std::string &index,
                        const FieldSelection &field, const std::string &body);
  std::string WithValueMutation(const std::string &root,
                                const std::string &place,
                                const std::string &type,
                                const std::string &slot,
                                const std::string &body, bool stored);
  std::string WriteResult(AccessInfo access, const std::string &type) const;
  std::string UpdateValue(AccessInfo access, const std::string &lhs,
                          const std::string &rhs, const std::string &type);
  llvm::Expected<std::string>
  Update(AccessInfo access, const std::string &place, const std::string &type,
         const std::string &index, const FieldSelection &field,
         llvm::ArrayRef<SourceEdit> edits);
  std::string PointerMutation(AccessInfo access, const std::string &place,
                              const std::string &delta,
                              const std::string &type);
  std::string WithBorrowedPointer(AccessReceiver receiver,
                                  const std::string &type,
                                  const std::string &place, const auto &use);

  const Source &source_;
  const RuleRegistry &rules_;
  Names &names_;
  Printer printer_;
  SupportCollector support_;
  std::string embedded_records_;
  std::string pending_pointer_casts_;
  llvm::DenseMap<std::pair<clang::QualType, clang::QualType>, std::string>
      pointer_casts_;
  llvm::DenseMap<const clang::FunctionDecl *, std::string> local_records_;
  llvm::DenseMap<const clang::Expr *, std::string> temporary_names_;
  llvm::DenseSet<const clang::TagDecl *> moved_records_;
  unsigned next_return_ = 0;
  const TypeFacts &types_;
  const llvm::DenseMap<const clang::Type *, unsigned> &native_format_types_;
  const llvm::DenseSet<const clang::VarDecl *> &hoisted_;
  const llvm::DenseSet<const clang::RecordDecl *> &byte_records_;
  const llvm::DenseSet<const clang::DeclRefExpr *> &cached_global_uses_;
  llvm::DenseMap<const clang::CompoundLiteralExpr *, std::string>
      static_literal_values_;
  llvm::DenseMap<clang::QualType, std::string> function_type_names_;
  std::set<std::string> boundary_wrappers_;
  std::set<std::string> field_helpers_;
  std::filesystem::path output_path_;
  PrivatePointerReprs *private_reprs_ = nullptr;
};
} // namespace cpp2rust::converter2::emit
