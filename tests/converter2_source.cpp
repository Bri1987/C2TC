// Source editing checks use real Clang AST locations and literal expected
// output.
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Tooling/Tooling.h>
#include <clang/Tooling/Transformer/SourceCode.h>
#include <llvm/Support/MemoryBuffer.h>

#include <string>
#include <unordered_map>

#include "converter2/source.h"

using namespace cpp2rust::converter2;
using clang::CharSourceRange;

namespace {
void Check(bool ok, const char *message) {
  if (!ok)
    llvm::report_fatal_error(message);
}

template <class T> T Take(llvm::Expected<T> result) {
  return llvm::cantFail(std::move(result));
}

void Reject(llvm::Error error) {
  Check(bool(error), "expected a diagnostic");
  Check(!llvm::toString(std::move(error)).empty(), "diagnostic has a message");
}

template <class T> void Reject(llvm::Expected<T> result) {
  Check(!result, "invalid source operation must not return a partial result");
  Reject(result.takeError());
}

struct Decls : clang::RecursiveASTVisitor<Decls> {
  std::unordered_map<std::string, clang::VarDecl *> vars;
  bool VisitVarDecl(clang::VarDecl *decl) {
    vars[decl->getNameAsString()] = decl;
    return true;
  }
};

std::unique_ptr<clang::ASTUnit>
Parse(llvm::StringRef code, const clang::tooling::FileContentMappings &files) {
  auto ast = clang::tooling::buildASTFromCodeWithArgs(
      code, {"-xc", "-std=c11", "-Wno-unknown-pragmas"}, "input.c",
      "clang-tool", std::make_shared<clang::PCHContainerOperations>(),
      clang::tooling::getClangStripDependencyFileAdjuster(), files);
  Check(ast && !ast->getDiagnostics().hasErrorOccurred(), "parse fixture");
  return ast;
}

struct Unit {
  // Tooling borrows virtual-header contents; keep them alive with the AST.
  clang::tooling::FileContentMappings files;
  std::unique_ptr<clang::ASTUnit> ast;
  Source source;
  Decls decls;

  explicit Unit(llvm::StringRef code,
                clang::tooling::FileContentMappings inputs = {})
      : files(std::move(inputs)), ast(Parse(code, files)),
        source(ast->getSourceManager(), ast->getLangOpts()) {
    decls.TraverseDecl(ast->getASTContext().getTranslationUnitDecl());
  }
  clang::FileID main() const { return ast->getSourceManager().getMainFileID(); }
  CharSourceRange init(const char *name) const {
    return CharSourceRange::getTokenRange(
        decls.vars.at(name)->getInit()->getSourceRange());
  }
  CharSourceRange chars(clang::FileID file, unsigned begin,
                        unsigned end) const {
    auto start = ast->getSourceManager().getLocForStartOfFile(file);
    return CharSourceRange::getCharRange(start.getLocWithOffset(begin),
                                         start.getLocWithOffset(end));
  }
};

void PreserveOriginalBytes() {
  constexpr auto original = R"(int f(void) {
    int x /* 保留注释 */ = 1;
    int y = 10;  // 这里也有数字 1
    return x + y;
}
)";
  Unit unit(original);
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  Check(Take(unit.source.Read(unit.init("x"))) == "1", "locate x by AST");
  Check(Take(unit.source.Read(unit.init("y"))) == "10", "read whole token");
  Check(Take(unit.source.Apply(unit.main(), {{unit.init("x"), "123"}})) ==
            R"(int f(void) {
    int x /* 保留注释 */ = 123;
    int y = 10;  // 这里也有数字 1
    return x + y;
}
)",
        "only the selected initializer changes");
  constexpr auto both = R"(int f(void) {
    int x /* 保留注释 */ = 123;
    int y = 0;  // 这里也有数字 1
    return x + y;
}
)";
  Check(Take(unit.source.Apply(unit.main(), {{unit.init("y"), "0"},
                                             {unit.init("x"), "123"}})) == both,
        "unordered shrinking/growing edits use original coordinates");
  Check(Take(unit.source.Apply(unit.main(), {{unit.init("x"), "123"},
                                             {unit.init("y"), "0"}})) == both,
        "disjoint edits are order independent");
  Check(Take(unit.source.Apply(unit.main(), {})) == original,
        "empty edit identity");
  Check(Take(unit.source.Read(unit.init("x"))) == "1",
        "input remains immutable");
}

void TokenAndFileBoundaries() {
  constexpr auto original =
      "/* 中文 */\r\nint n = (12345);\r\nconst char *s = \"a\\\"b\\\\c\";";
  Unit unit(original);
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  Check(Take(unit.source.Read(unit.init("n"))) == "(12345)",
        "parentheses included");
  Check(Take(unit.source.Read(unit.init("s"))) == R"("a\"b\\c")",
        "escaped literal spelling");
  Check(Take(unit.source.Apply(unit.main(), {{unit.init("s"), "\"z\""},
                                             {unit.init("n"), "(7)"}})) ==
            "/* 中文 */\r\nint n = (7);\r\nconst char *s = \"z\";",
        "UTF-8 byte offsets, CRLF and absent final newline preserved");

  Unit boundaries("int ab;");
  auto &source = boundaries.source;
  auto file = boundaries.main();
  llvm::cantFail(source.AddFile(file, "int ab;"));
  Check(Take(source.Apply(file, {{boundaries.chars(file, 5, 6), "B"},
                                 {boundaries.chars(file, 4, 5), "A"}})) ==
            "int AB;",
        "adjacent ranges remain separate edits");
  Check(Take(source.Apply(file,
                          {{boundaries.chars(file, 7, 7), "// last"},
                           {boundaries.chars(file, 0, 0), "/* first */"}})) ==
            "/* first */int ab;// last",
        "insert at beginning and EOF");
  Check(Take(source.Apply(file, {{boundaries.chars(file, 0, 7), ""}})).empty(),
        "whole-file deletion");
  Unit empty("");
  llvm::cantFail(empty.source.AddFile(empty.main(), ""));
  Check(Take(empty.source.Apply(empty.main(), {})).empty(),
        "empty file identity");
  Check(Take(empty.source.Apply(empty.main(), {{empty.chars(empty.main(), 0, 0),
                                                "int x;"}})) == "int x;",
        "insert into empty file");

  Unit declaration("int gone = 1; // keep\nint keep = 2;");
  llvm::cantFail(declaration.source.AddFile(
      declaration.main(), "int gone = 1; // keep\nint keep = 2;"));
  auto range = clang::tooling::getExtendedRange(
      *declaration.decls.vars.at("gone"), clang::tok::semi,
      declaration.ast->getASTContext());
  Check(Take(declaration.source.Read(range)) == "int gone = 1;",
        "reuse Clang semicolon extension");
  Check(Take(declaration.source.Apply(declaration.main(), {{range, ""}})) ==
            " // keep\nint keep = 2;",
        "declaration terminator and following comment");
}

void RejectConflictsAtomically() {
  constexpr auto original = "int x = (1 + 2);";
  Unit unit(original);
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  auto parent = unit.init("x");
  auto *sum = clang::cast<clang::BinaryOperator>(
      unit.decls.vars.at("x")->getInit()->IgnoreParenImpCasts());
  auto child = CharSourceRange::getTokenRange(sum->getRHS()->getSourceRange());
  Check(Take(unit.source.Read(child)) == "2", "child range from AST");
  auto insertion =
      CharSourceRange::getCharRange(child.getBegin(), child.getBegin());
  auto file = unit.main();
  Reject(unit.source.Apply(file, {{parent, "0"}, {child, "3"}}));
  Reject(unit.source.Apply(file, {{child, "3"}, {parent, "0"}}));
  Reject(unit.source.Apply(file, {{parent, ""}, {child, ""}}));
  Reject(unit.source.Apply(file, {{child, "3"}, {child, "3"}}));
  Reject(unit.source.Apply(file, {{insertion, "a"}, {insertion, "aa"}}));
  Reject(unit.source.Apply(file, {{parent, "0"}, {insertion, "a"}}));
  Reject(unit.source.Apply(file, {{child, "0"}, {insertion, "a"}}));
  Reject(unit.source.Read({}));
  Reject(unit.source.Apply(file, {{child, "3"}, {{}, "invalid"}}));
  Reject(unit.source.Read(unit.chars(file, 4, 0)));
  Check(Take(unit.source.Apply(file, {})) == original,
        "failed batches never mutate input");
  Check(Take(unit.source.Apply(file, {{child, "3"}})) == "int x = (1 + 3);",
        "valid batch works after rejected batches");
  Check(Take(unit.source.Apply(file, {{parent, "(1 + 3)"}})) ==
            "int x = (1 + 3);",
        "a caller-composed parent is one final edit");
}

void OriginalExtentAndInjectedFiles() {
  // 这里只检查追加内容与原文的边界；真实前端接线在 converter2_state.cpp 验收。
  constexpr auto original = "int x = 1;";
  Unit unit(std::string(original) +
            "\n;\n#pragma cpp2rust_rules\nint injected = 2;");
  auto file = unit.main();
  auto &source = unit.source;
  Reject(source.Apply(file, {}));
  Reject(source.Read(unit.init("x")));
  Reject(source.AddFile({}, original));
  Reject(source.AddFile(file, "int x = 9;"));
  llvm::cantFail(source.AddFile(file, original));
  llvm::cantFail(source.AddFile(file, original));
  Reject(source.AddFile(file, "int x"));
  Reject(source.Read(unit.init("injected")));
  Reject(source.Apply(file,
                      {{unit.init("x"), "3"}, {unit.init("injected"), "4"}}));
  Reject(source.Read(unit.chars(file, 0, sizeof("int x = 1;"))));
  auto eof =
      unit.chars(file, sizeof("int x = 1;") - 1, sizeof("int x = 1;") - 1);
  Check(Take(source.Apply(file, {{eof, "\n"}})) == "int x = 1;\n",
        "original EOF before suffix");
  Check(Take(source.Apply(file, {{unit.init("x"), "3"}})) == "int x = 3;",
        "appended pragma and declarations excluded");
  Check(Take(source.Apply(file, {})) == original,
        "original extent stays frozen");

  auto &sm = unit.ast->getSourceManager();
  // 同 c2trustc/converter2/rules/rules_loader.cpp::PragmaHandler::HandlePragma
  // 的缓冲种类/API。
  auto rules = sm.createFileID(
      llvm::MemoryBuffer::getMemBufferCopy("int rule;", "<converter2-rules>"),
      clang::SrcMgr::C_System);
  Reject(source.AddFile(rules, "int rule;"));
  Reject(source.Read(unit.chars(rules, 0, 9)));
  Reject(source.Apply(rules, {}));
  Reject(source.Apply(file, {{unit.chars(rules, 0, 9), ""}}));
}

void DistinguishIncludeInstances() {
  constexpr auto header = "int FIELD = 7;\n";
  constexpr auto original = R"(#define FIELD first
#include "repeat.h"
#undef FIELD
#define FIELD second
#include "repeat.h"
)";
  Unit unit(original, {{"repeat.h", header}});
  auto &sm = unit.ast->getSourceManager();
  auto first = sm.getFileID(unit.init("first").getBegin());
  auto second = sm.getFileID(unit.init("second").getBegin());
  Check(first != second && sm.getBufferName(unit.init("first").getBegin()) ==
                               sm.getBufferName(unit.init("second").getBegin()),
        "real repeated include has distinct FileIDs with one path");
  llvm::cantFail(unit.source.AddFile(first, header));
  Reject(unit.source.Read(unit.init("second")));
  llvm::cantFail(unit.source.AddFile(second, header));
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  Check(Take(unit.source.Apply(first, {{unit.init("first"), "11"}})) ==
            "int FIELD = 11;\n",
        "edit first include instance");
  Check(Take(unit.source.Apply(second, {})) == header,
        "second instance is unchanged");
  Check(Take(unit.source.Apply(unit.main(), {})) == original,
        "main input is unchanged");
  Reject(unit.source.Apply(first, {{unit.init("second"), "11"}}));
  Reject(unit.source.Read(CharSourceRange::getTokenRange(
      unit.init("first").getBegin(), unit.init("second").getEnd())));
}

void MacroLocationsNeedPlanning() {
  constexpr auto original = R"(#define NUMBER 12
#define ID(x) x
#define TWICE(x) ((x) + (x))
#define JOIN(a, b) a##b
#define STR(x) #x
int a = NUMBER;
int b = ID(4);
int c = TWICE(5);
int d = JOIN(1, 2);
const char *e = STR(word);
int f = (NUMBER);
)";
  Unit unit(original);
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  for (auto name : {"a", "b", "c", "d", "e"}) {
    Reject(unit.source.Read(unit.init(name)));
    Reject(unit.source.Apply(unit.main(), {{unit.init(name), "0"}}));
  }
  // File-located enclosing syntax can be read. Whether its interior macro can
  // be retained/replaced in TrustC remains a semantic-planning responsibility.
  Check(Take(unit.source.Read(unit.init("f"))) == "(NUMBER)",
        "file-located parent range");
  Check(Take(unit.source.Apply(unit.main(), {})) == original,
        "macro definitions unchanged");
  Reject(unit.source.CheckPlainInput(unit.main()));
}

void ComposeOriginalRange() {
  constexpr auto original = "/* #if 0 */ int x = (1 + 2);\n";
  Unit unit(original);
  llvm::cantFail(unit.source.AddFile(unit.main(), original));
  llvm::cantFail(unit.source.CheckPlainInput(unit.main()));
  auto parent = unit.init("x");
  auto one = std::string_view(original).find('1');
  auto child = unit.chars(unit.main(), one, one + 1);
  Check(Take(unit.source.Compose(parent, {})) == "(1 + 2)",
        "empty composition preserves its parent");
  Check(Take(unit.source.Compose(parent, {{child, "123"}})) == "(123 + 2)",
        "compose uses original coordinates and preserves adjacent bytes");
  Reject(unit.source.Compose(parent, {{unit.chars(unit.main(), 0, 1), ""}}));
}
} // namespace

int main() {
  PreserveOriginalBytes();
  TokenAndFileBoundaries();
  RejectConflictsAtomically();
  OriginalExtentAndInjectedFiles();
  DistinguishIncludeInstances();
  MacroLocationsNeedPlanning();
  ComposeOriginalRange();
  llvm::outs() << "converter2 source: exact bytes, boundaries, conflicts, "
                  "origins and macros: PASS\n";
}
