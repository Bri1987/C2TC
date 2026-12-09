// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "frontend_action.h"

#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/PreprocessorOptions.h>
#include <llvm/Config/llvm-config.h>
#include <llvm/Support/MemoryBuffer.h>

namespace cpp2rust {
namespace {
class UserFiles : public clang::PPCallbacks {
public:
  // 把实际读到的用户头文件补入列表；同一路径的两次 include 分别记录。
  UserFiles(const clang::SourceManager &sm, FrontendAction::Inputs &inputs)
      : sm_(sm), inputs_(inputs) {}

  // 主文件已经登记了原始边界；其余用户文件使用完整缓冲。
  void LexedFileChanged(clang::FileID file, LexedFileChangeReason reason,
                        clang::SrcMgr::CharacteristicKind kind, clang::FileID,
                        clang::SourceLocation) override {
    auto main = sm_.getMainFileID();
    if (reason != LexedFileChangeReason::EnterFile ||
        kind != clang::SrcMgr::C_User || file == main)
      return;
    auto entry = sm_.getFileEntryRefForID(file);
    if (!entry)
      return;
    auto original = sm_.getBufferData(file);
    if (!inputs_.empty() && entry == sm_.getFileEntryRefForID(main))
      original = original.take_front(inputs_.front().original.size());
    inputs_.push_back({file, original, {}});
  }

  void MacroExpands(const clang::Token &name, const clang::MacroDefinition &def,
                    clang::SourceRange range,
                    const clang::MacroArgs *) override {
    const auto *info = def.getMacroInfo();
    if (info && info->isObjectLike() && info->tokens().size() == 1 &&
        info->tokens().front().getIdentifierInfo() == name.getIdentifierInfo())
      return;
    auto loc = sm_.getExpansionLoc(range.getBegin());
    if (loc.isInvalid())
      return;
    auto [file, offset] = sm_.getDecomposedLoc(loc);
    for (auto &input : inputs_)
      if (input.file == file && input.first_macro.isInvalid() &&
          offset < input.original.size()) {
        input.first_macro = loc;
        break;
      }
  }

  void InclusionDirective(clang::SourceLocation hash, const clang::Token &kind,
                          llvm::StringRef name, bool angled,
                          clang::CharSourceRange filename,
#if LLVM_VERSION_MAJOR == 15
                          llvm::Optional<clang::FileEntryRef> file,
                          llvm::StringRef, llvm::StringRef,
                          const clang::Module *module,
#else
                          clang::OptionalFileEntryRef file, llvm::StringRef,
                          llvm::StringRef, const clang::Module *, bool imported,
#endif
                          clang::SrcMgr::CharacteristicKind type) override {
#if LLVM_VERSION_MAJOR == 15
    const bool imported = module != nullptr;
#endif
    if (!file || imported || type == clang::SrcMgr::C_User ||
        !kind.getIdentifierInfo()->isStr("include"))
      return;
    auto [including, offset] = sm_.getDecomposedLoc(hash);
    for (auto &input : inputs_)
      if (input.file == including && offset < input.original.size()) {
        std::string operand;
        const bool expanded = filename.getBegin().isMacroID();
        if ((expanded || !angled) && !name.contains('>'))
          operand = "<" + name.str() + ">";
        else if (expanded)
          operand = '"' + name.str() + '"';
        input.system_includes.push_back({hash, std::move(operand)});
        break;
      }
  }

  void FileSkipped(const clang::FileEntryRef &entry, const clang::Token &name,
                   clang::SrcMgr::CharacteristicKind kind) override {
    if (kind != clang::SrcMgr::C_User)
      return;
    auto loc = sm_.getExpansionLoc(name.getLocation());
    for (auto &input : inputs_)
      if (input.file == sm_.getFileID(loc)) {
        input.skipped_includes.emplace_back(loc, entry);
        break;
      }
  }

  void PragmaDirective(clang::SourceLocation loc,
                       clang::PragmaIntroducerKind introducer) override {
    pragma_candidate_ = {};
    if (loc.isInvalid())
      return;
    auto [file, offset] = sm_.getDecomposedLoc(sm_.getExpansionLoc(loc));
    for (auto &input : inputs_)
      if (input.file == file && offset < input.original.size()) {
        if (introducer == clang::PIK_HashPragma)
          input.active_pragmas.push_back(loc);
        else if (input.pragma_operator.isInvalid())
          pragma_candidate_ = input.pragma_operator = loc;
        break;
      }
  }

  void PragmaDiagnosticPush(clang::SourceLocation loc,
                            llvm::StringRef) override {
    RecognizeDiagnosticOperator(loc);
  }
  void PragmaDiagnosticPop(clang::SourceLocation loc,
                           llvm::StringRef) override {
    RecognizeDiagnosticOperator(loc);
  }
  void PragmaDiagnostic(clang::SourceLocation loc, llvm::StringRef,
                        clang::diag::Severity, llvm::StringRef) override {
    RecognizeDiagnosticOperator(loc);
  }

  // 有些头文件读到 pragma 后才被标成系统头，这时把它从列表中移除。
  void FileChanged(clang::SourceLocation loc, FileChangeReason reason,
                   clang::SrcMgr::CharacteristicKind, clang::FileID) override {
    if (reason == SystemHeaderPragma)
      std::erase_if(inputs_, [&](const auto &input) {
        return input.file == sm_.getFileID(loc);
      });
  }

private:
  // Clang applied these diagnostics to the original expansion. There are
  // no C tokens to emit for a diagnostic-only operator.
  void RecognizeDiagnosticOperator(clang::SourceLocation loc) {
    if (pragma_candidate_.isInvalid() ||
        sm_.getExpansionLoc(pragma_candidate_) != sm_.getExpansionLoc(loc))
      return;
    for (auto &input : inputs_)
      if (input.pragma_operator == pragma_candidate_) {
        input.pragma_operator = {};
        break;
      }
    pragma_candidate_ = {};
  }

  const clang::SourceManager &sm_;
  FrontendAction::Inputs &inputs_;
  clang::SourceLocation pragma_candidate_;
};
} // namespace

FrontendAction::FrontendAction(CreateConsumer create_consumer,
                               std::string pragma_name)
    : create_consumer_(std::move(create_consumer)),
      pragma_name_(std::move(pragma_name)) {}

bool FrontendAction::BeginInvocation(clang::CompilerInstance &ci) {
  auto &diagnostics = ci.getDiagnostics();
  if (!create_consumer_) {
    diagnostics.Report(diagnostics.getCustomDiagID(
        clang::DiagnosticsEngine::Error,
        "[C2TC-INTERNAL] frontend requires a consumer factory"));
    return false;
  }
  originals_.clear();
  inputs_.clear();
  for (const auto &input : ci.getFrontendOpts().Inputs) {
    if (!input.isFile()) {
      diagnostics.Report(diagnostics.getCustomDiagID(
          clang::DiagnosticsEngine::Error, "rule input must have a file name"));
      return false;
    }
    auto path = input.getFile();
    auto buffer = ci.getFileManager().getBufferForFile(path);
    if (!buffer) {
      diagnostics.Report(diagnostics.getCustomDiagID(
          clang::DiagnosticsEngine::Error, "cannot read input %0: %1"))
          << path << buffer.getError().message();
      return false;
    }
    auto original = (*buffer)->getBuffer();
    originals_[path] = original.str();
    // When C code includes itself to instantiate a macro-based variant, the
    // remapped buffer is reused. Only the top-level parse loads the rules.
    auto code = original.str() + "\n#if __INCLUDE_LEVEL__ == 0\n;\n#pragma " +
                pragma_name_ + "\n#endif\n";
    ci.getPreprocessorOpts().addRemappedFile(
        path, llvm::MemoryBuffer::getMemBufferCopy(code, path).release());
  }
  return true;
}

bool FrontendAction::BeginSourceFileAction(clang::CompilerInstance &ci) {
  ci.getPreprocessor().addPPCallbacks(
      std::make_unique<UserFiles>(ci.getSourceManager(), inputs_));
  return true;
}

std::unique_ptr<clang::ASTConsumer>
FrontendAction::CreateASTConsumer(clang::CompilerInstance &ci,
                                  llvm::StringRef file) {
  auto original = originals_.find(file);
  if (original == originals_.end()) {
    ci.getDiagnostics().Report(ci.getDiagnostics().getCustomDiagID(
        clang::DiagnosticsEngine::Error,
        "[C2TC-INTERNAL] main input was not captured before rule injection"));
    return nullptr;
  }
  inputs_.push_back(
      {ci.getSourceManager().getMainFileID(), original->second, {}});
  return create_consumer_(ci, inputs_);
}
} // namespace cpp2rust
