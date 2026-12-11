#pragma once

#include <filesystem>
#include <map>
#include <utility>
#include <variant>

#include "converter2/source.h"

namespace cpp2rust::converter2 {

// A file keeps its own spelling segments interleaved with local includes.
// During the joint AST parse each segment has a range in the same C buffer.
using FilePart = std::variant<clang::tooling::Range, std::filesystem::path>;
using TrustCFileMap = std::map<std::filesystem::path, std::vector<FilePart>>;

class TrustCFiles {
public:
  explicit TrustCFiles(std::filesystem::path root = {})
      : root_(std::move(root)) {}
  llvm::Error Add(const std::filesystem::path &main, llvm::StringRef text,
                  llvm::ArrayRef<IncludeBoundary> includes,
                  llvm::ArrayRef<DeclarationSpan> declarations = {},
                  llvm::ArrayRef<SourceLine> lines = {});
  llvm::Error Compose();
  const std::string &source() const { return source_; }
  const TrustCFileMap &files() const { return files_; }
  const std::vector<SourceLine> &lines() const { return lines_; }
  const std::filesystem::path &root() const { return root_; }

private:
  struct PrototypeSpelling {
    std::string signature;
    std::string text;
    bool default_visibility;
    bool operator==(const PrototypeSpelling &) const = default;
  };
  struct Spelling {
    std::string text;
    std::vector<SourceLine> lines;
    // Locations are metadata and do not affect shared-header equivalence.
    bool operator==(const Spelling &other) const { return text == other.text; }
  };
  struct RecordSpelling {
    std::string name;
    std::string text;
    bool operator==(const RecordSpelling &) const = default;
  };
  using InputPart = std::variant<Spelling, std::filesystem::path,
                                 PrototypeSpelling, RecordSpelling>;
  bool IsEmptyInclude(const std::filesystem::path &path) const;
  bool CompatibleHeaderVariants(llvm::ArrayRef<InputPart> a,
                                llvm::ArrayRef<InputPart> b) const;
  static bool HasAllPrototypes(llvm::ArrayRef<InputPart> candidate,
                               llvm::ArrayRef<InputPart> other);
  void Append(const std::filesystem::path &input);
  std::filesystem::path Target(const std::filesystem::path &input) const;

  std::filesystem::path root_;
  std::vector<std::filesystem::path> units_;
  std::map<std::filesystem::path, std::vector<InputPart>> inputs_;
  TrustCFileMap files_;
  std::map<std::pair<std::string, std::string>, clang::tooling::Range>
      shared_records_;
  std::string source_;
  std::vector<SourceLine> lines_;
};
} // namespace cpp2rust::converter2
