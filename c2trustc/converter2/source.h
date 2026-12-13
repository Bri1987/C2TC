#pragma once

#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Tooling/Core/Replacement.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/Support/Error.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace clang::syntax {
class TokenBuffer;
}

namespace cpp2rust::converter2 {

// 把 range 选中的那段原文换成 text。
// range 的起止位置相同就是插入；text 为空就是删除选中的文字。
struct SourceEdit {
  clang::CharSourceRange range;
  std::string text;
};

// A copied token's byte offset in the current buffer and its original location.
struct SourceLine {
  unsigned offset;
  unsigned line;
  unsigned file = 0;
};

// Boundaries of expanded user includes in a normalized input. An empty path
// returns to the including file. Offsets follow subsequent spelling edits.
struct IncludeBoundary {
  unsigned offset;
  std::string path;
  bool skipped = false;
  bool inline_in_unit = false;
  bool empty = false;
};

struct SystemInclude {
  clang::SourceLocation hash;
  // Empty when the original include spelling can be replayed as-is.
  std::string operand;
};

// A declaration kept as a separate part of a split output file.
struct DeclarationSpan {
  unsigned begin;
  unsigned end;
  std::string signature;
  bool default_visibility = false;
  enum Kind { Prototype, SharedRecord, UnitDefinition } kind = Prototype;
};

// 先用 AddFile 告诉它哪些是用户原文，再用 Read 取文字、Apply 做替换。
// 使用的是 Clang 已经读入的源码；使用完之前不能释放这些源码和 Clang 对象。
class Source {
public:
  using SkippedInclude = std::pair<clang::SourceLocation, clang::FileEntryRef>;
  // 记住 Clang 提供的源码和语言设置，后面用它们找位置；此时还没有可修改的文件。
  Source(const clang::SourceManager &sm, const clang::LangOptions &opts,
         llvm::StringRef line_marker = {},
         const std::vector<SourceLine> *origins = nullptr)
      : sm_(sm), opts_(opts), line_marker_(line_marker), origins_(origins) {}

  std::string WithOriginalLine(clang::SourceLocation loc,
                               std::string text) const;

  // 告诉 Source：这个文件真正的用户源码是 original。
  // 例如在 int x = 1; 后追加了规则 pragma，这里只登记 int x = 1;。
  // 检查它与 Clang 读到的文件开头完全相同，后面追加的内容不参与输出。
  // 不接受系统头或规则文件；同一文件再次登记时，必须还是同一段原文。
  llvm::Error AddFile(clang::FileID file, llvm::StringRef original,
                      clang::SourceLocation first_macro = {},
                      llvm::ArrayRef<SystemInclude> system_includes = {},
                      llvm::ArrayRef<clang::SourceLocation> active_pragmas = {},
                      llvm::ArrayRef<SkippedInclude> skipped_includes = {});

  // 取出 range 选中的原文，例如选中 x + 1 就返回文字 "x + 1"。
  // 找不到这段原文就返回错误。返回值直接指向原文内存，原文释放后不能继续使用。
  llvm::Expected<llvm::StringRef> Read(clang::CharSourceRange range) const;
  llvm::Error CheckPlainInput(clang::FileID file) const;
  // Freeze active branches and macro invocations for a second parse. Edits
  // to the resulting AST still use physical ranges in its source snapshot.
  llvm::Expected<std::string>
  NormalizePreprocessor(clang::FileID file,
                        const clang::syntax::TokenBuffer &tokens,
                        std::vector<IncludeBoundary> *includes = nullptr,
                        std::vector<SourceLine> *lines = nullptr) const;
  // Close TU-local pragma state before concatenating another source file.
  llvm::Expected<std::string>
  IsolatePragmas(clang::FileID file, std::string text,
                 std::vector<IncludeBoundary> *includes = nullptr,
                 std::vector<DeclarationSpan> *declarations = nullptr,
                 std::vector<SourceLine> *lines = nullptr) const;
  llvm::Expected<std::string>
  Compose(clang::CharSourceRange parent,
          llvm::ArrayRef<SourceEdit> children) const;

  // 把 edits 指定的几处原文换成新内容，返回完整的新源码。
  // 位置都按修改前的原文计算；前一处替换变长，不会让后一处改错位置。
  // 两处修改互相覆盖，或在同一点插入多段文字，就报错，需要先合成一次修改。
  // 有一处不合法就整次失败；没有修改则原样返回。原文和磁盘文件都不会被改动。
  // 这里只负责替换文字，应该替换什么由调用方决定。
  llvm::Expected<std::string>
  Apply(clang::FileID file, llvm::ArrayRef<SourceEdit> edits,
        std::vector<IncludeBoundary> *includes = nullptr,
        std::vector<DeclarationSpan> *declarations = nullptr,
        std::vector<SourceLine> *lines = nullptr) const;

  // 记下这段文字来自哪个文件，以及起点和长度（按字节计数）。
  struct LocatedRange {
    clang::FileID file;
    clang::tooling::Range bytes;
  };
  // 把 AST 中的位置换算成：哪个文件、从第几个字节开始、取多少字节。
  // 例如 int x = 123; 中的 123，从第 8 个字节开始，长度为 3（从 0 计数）。
  // 宏展开的位置、系统头、跨文件或超出已登记原文的位置都报错。
  llvm::Expected<LocatedRange> Locate(clang::CharSourceRange range) const;

private:
  llvm::Expected<std::string>
  Apply(LocatedRange parent, llvm::ArrayRef<SourceEdit> edits,
        std::vector<IncludeBoundary> *includes = nullptr,
        std::vector<DeclarationSpan> *declarations = nullptr,
        std::vector<SourceLine> *lines = nullptr) const;
  const clang::SourceManager &sm_;
  const clang::LangOptions &opts_;
  llvm::StringRef line_marker_;
  const std::vector<SourceLine> *origins_;
  struct Snapshot {
    llvm::StringRef text;
    clang::SourceLocation first_macro;
    std::vector<SystemInclude> system_includes;
    std::vector<clang::SourceLocation> active_pragmas;
    std::vector<clang::tooling::Range> preserved_pragmas;
    std::vector<SkippedInclude> skipped_includes;
  };
  llvm::DenseMap<clang::FileID, Snapshot> originals_;
};

using TokenDigest = std::array<uint8_t, 32>;
TokenDigest ExpandedTokenDigest(const clang::syntax::TokenBuffer &tokens,
                                llvm::StringRef excluded_buffer);

// A self-referential object macro such as the standard stream name
// `stdin` can leave exactly the same token at its call site.
bool HasDirectSpelling(clang::SourceLocation loc,
                       const clang::SourceManager &sm,
                       const clang::LangOptions &opts);
} // namespace cpp2rust::converter2
