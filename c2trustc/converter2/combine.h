#pragma once

#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "converter2/support.h"

namespace clang {
class ASTContext;
}

namespace cpp2rust::converter2 {
class Source;
struct IncludeBoundary;
struct DeclarationSpan;
struct SourceLine;

// These descriptions outlive the AST that was used to collect them.
struct UnitInterface {
  bool defines_main = false;
  std::map<std::string, std::string> symbols;
  std::map<std::string, std::string> tags;
  std::map<std::string, std::set<std::string>> tag_headers;
  std::map<std::string, std::string> aliases;
  std::set<std::string> identifiers;
};

UnitInterface DescribeUnit(const clang::ASTContext &ctx, clang::FileID input);

class UnitComposition {
public:
  explicit UnitComposition(const std::vector<std::string> &files = {});
  llvm::Error Add(unsigned unit, const UnitInterface &interface);
  void PrepareNames();
  bool IsShared(llvm::StringRef tag, unsigned unit,
                llvm::StringRef header = {}) const;
  bool OwnsDefinition(llvm::StringRef tag, unsigned unit) const;
  std::string LocalName(unsigned unit, llvm::StringRef name,
                        llvm::StringRef header = {}) const;
  std::string TagName(llvm::StringRef key, unsigned unit,
                      llvm::StringRef header = {}) const;
  std::string AliasName(llvm::StringRef name, unsigned unit,
                        llvm::StringRef header = {}) const;
  std::string PredefinedName(llvm::StringRef function, unsigned kind) const;
  std::string EnumeratorName(llvm::StringRef key, llvm::StringRef name,
                             unsigned unit, llvm::StringRef header = {}) const;

private:
  struct Definition {
    unsigned unit;
    std::string schema;
    std::set<unsigned> users;
    std::set<std::string, std::less<>> headers;
  };
  std::map<std::string, std::string, std::less<>> symbols_;
  std::map<std::string, Definition, std::less<>> tags_;
  std::map<std::string, std::set<std::string>, std::less<>> aliases_;
  std::map<std::string, std::string, std::less<>> tag_names_;
  std::vector<std::string> unit_names_;
  mutable SymbolTable names_;
};

// Isolate internal identifiers and retain one definition of each compatible
// shared tag before parsing the combined source.
llvm::Expected<std::string>
ComposeUnit(const clang::ASTContext &ctx, clang::FileID input,
            const Source &source, const UnitComposition &composition,
            unsigned unit, std::vector<IncludeBoundary> *includes = nullptr,
            std::vector<DeclarationSpan> *declarations = nullptr,
            std::vector<SourceLine> *lines = nullptr);
} // namespace cpp2rust::converter2
