// Architecture checks: no TrustC runtime, generated case files or benchmarks.
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Frontend/TextDiagnosticBuffer.h>
#include <clang/Tooling/CompilationDatabase.h>
#include <clang/Tooling/Syntax/Tokens.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/FileSystem.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <unordered_map>

#include "ast_consumer.h"
#include "converter2/analysis.h"
#include "converter2/combine.h"
#include "converter2/converter.h"
#include "converter2/models/boxed_vars.h"
#include "converter2/printer.h"
#include "converter2/rules/registry.h"
#include "converter2/rules/rules_loader.h"
#include "converter2/source.h"
#include "converter2/support.h"
#include "frontend_action.h"
#include "protocols/plan.h"

using namespace cpp2rust::converter2;
using cpp2rust::FrontendAction;
using cpp2rust::FrontendActionFactory;
namespace fs = std::filesystem;

namespace {
using Process =
    std::function<llvm::Error(clang::Sema &, Source &, const RuleRegistry &)>;
void Check(bool ok, const char *message) {
  if (!ok)
    llvm::report_fatal_error(message);
}

template <class T> void Reject(llvm::Expected<T> result, const char *message) {
  Check(!result, message);
  llvm::consumeError(result.takeError());
}

struct TemporaryRules {
  fs::path root;
  TemporaryRules() {
    llvm::SmallString<128> path;
    auto prefix = fs::temp_directory_path() / "converter2-state";
    Check(!llvm::sys::fs::createUniqueDirectory(prefix.string(), path),
          "create temporary rule directory");
    root = path.str().str();
  }
  ~TemporaryRules() { fs::remove_all(root); }
};

void Write(const fs::path &path, const std::string &text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path);
  out << text;
  Check(out.good(), "write rule fixture");
}

void WriteRules(const fs::path &root, const std::string &tag) {
  for (auto model : {"unsafe", "refcount"}) {
    bool checked = std::string_view(model) == "refcount";
    std::string name = tag + (checked ? "Checked" : "Raw");
    llvm::json::Object call{
        {"params",
         llvm::json::Object{{"a0", llvm::json::Object{{"type", "int"}}}}},
        {"return_type", llvm::json::Object{{"type", "int"}}},
        {"is_function_call", true},
        {"body", llvm::json::Array{llvm::json::Object{{"text", name}}}}};
    llvm::json::Object ir{
        {"t0", llvm::json::Object{{"type", name}}},
        {"t1", llvm::json::Object{{"type", name + "Handle"},
                                  {"is_refcount_pointer", checked}}},
        {"f0", std::move(call)}};
    std::string text;
    llvm::raw_string_ostream(text) << llvm::json::Value(std::move(ir));
    Write(root / "target/sample" / (std::string("ir_") + model + ".json"),
          text);
  }
  Write(root / "index/c.json", R"({"common":"","rules":{"library_call":[
    {"dir":"sample","name":"f0",
     "text":"int f0(int x) { return library_call(x); }\n"}]}})");
  Write(root / "index/cpp.json", "{\"common\":\"" + tag + "\",\"rules\":{}}");
}

struct Decls : clang::RecursiveASTVisitor<Decls> {
  std::unordered_map<std::string, clang::VarDecl *> vars;
  std::unordered_map<std::string, clang::FunctionDecl *> functions;
  std::vector<clang::CallExpr *> calls;
  bool VisitVarDecl(clang::VarDecl *decl) {
    vars[decl->getNameAsString()] = decl;
    return true;
  }
  bool VisitCallExpr(clang::CallExpr *expr) {
    calls.push_back(expr);
    return true;
  }
  bool VisitFunctionDecl(clang::FunctionDecl *decl) {
    functions[decl->getNameAsString()] = decl;
    return true;
  }
};

struct Unit {
  std::unique_ptr<clang::ASTUnit> ast;
  Decls decls;
  Unit(llvm::StringRef code, bool cxx = false, const char *file = "input.c")
      : ast(clang::tooling::buildASTFromCodeWithArgs(
            code,
            cxx ? std::vector<std::string>{"-xc++", "-std=c++17"}
                : std::vector<std::string>{"-xc", "-std=c11"},
            file)) {
    Check(ast && !ast->getDiagnostics().hasErrorOccurred(), "parse input");
    decls.TraverseDecl(ast->getASTContext().getTranslationUnitDecl());
  }
};

constexpr const char *kC = R"(
# 1 "library.h" 1 3
int library_call(int);
typedef long Count;
typedef struct Handle { int value; } Handle;
# 1 "input.c" 2
int cpp2rust_rules_sample_f0(int x) { return library_call(x); }
typedef Count cpp2rust_rules_sample_t0;
typedef Handle cpp2rust_rules_sample_t1;
static int warm;
static int cold;
int run(int n) {
  Count count = 1;
  Handle handle = {0};
  int addressed = 7;
  int *p = &addressed;
  int plain = n;
  int values[2] = {1, 2};
  return library_call(count + handle.value + *p + plain + values[0]);
}
)";

void CheckMatch(const RuleRegistry &rules, Unit &unit,
                const std::string &name) {
  Check(rules.MappedType(unit.decls.vars.at("count")->getType()) == name,
        "type rule uses its own catalog");
  auto [rule, args] = rules.Search(unit.decls.calls.back());
  Check(rule && args.empty() && rule->is_function_call &&
            rule->body.size() == 1,
        "C call rule still matches");
  Check(std::get<TranslationRule::TextFragment>(rule->body[0]).text == name,
        "expression rule uses its own catalog");
}

// 通过共用的 FrontendActionFactory 解析内存中的文件；测试不自行读取原文或追加
// pragma。
bool RunFrontend(RuleCatalog &catalog, Process process,
                 const clang::tooling::FileContentMappings &inputs,
                 const clang::tooling::FileContentMappings &headers = {},
                 llvm::ArrayRef<std::string> extra_flags = {},
                 std::function<void(clang::Preprocessor &)> prepare = {}) {
  std::vector<std::string> flags{"-xc", "-std=c11", "-isystem", "tool-system"};
  flags.insert(flags.end(), extra_flags.begin(), extra_flags.end());
  clang::tooling::FixedCompilationDatabase database(fs::current_path().string(),
                                                    flags);
  std::vector<std::string> names;
  for (const auto &[name, code] : inputs)
    names.push_back(fs::absolute(name).string());
  auto files = inputs;
  files.insert(files.end(), headers.begin(), headers.end());
  for (auto &[name, code] : files)
    name = fs::absolute(name).string();
  clang::TextDiagnosticBuffer diagnostics;
  clang::tooling::ClangTool tool(database, names);
  tool.setDiagnosticConsumer(&diagnostics);
  for (const auto &[name, code] : files)
    tool.mapVirtualFile(name, code);
  FrontendAction::CreateConsumer create;
  if (process)
    create = [&](clang::CompilerInstance &ci,
                 const FrontendAction::Inputs &originals) {
      ci.getPreprocessor().AddPragmaHandler(
          new RulesLoader::PragmaHandler(ci, catalog));
      if (prepare)
        prepare(ci.getPreprocessor());
      return std::make_unique<cpp2rust::ASTConsumer>([&](clang::ASTContext &) {
        if (ci.getDiagnostics().hasErrorOccurred())
          return;
        // 前端提供真实原文与 FileID；这里只接入新引擎已有的 Source 和规则查询。
        auto run = [&]() -> llvm::Error {
          Source source(ci.getSourceManager(), ci.getLangOpts());
          for (const auto &input : originals)
            if (auto error = source.AddFile(
                    input.file, input.original, input.first_macro,
                    input.system_includes, input.active_pragmas))
              return error;
          RuleRegistry rules(ci.getSema(), catalog);
          return process(ci.getSema(), source, rules);
        };
        if (auto error = run())
          ci.getDiagnostics().Report(ci.getDiagnostics().getCustomDiagID(
              clang::DiagnosticsEngine::Error, "%0"))
              << llvm::toString(std::move(error));
      });
    };
  FrontendActionFactory factory(std::move(create), RulesLoader::kPragmaName);
  int status = tool.run(&factory);
  if (status)
    for (auto it = diagnostics.err_begin(); it != diagnostics.err_end(); ++it)
      llvm::errs() << it->second << '\n';
  Check(status == 0 || diagnostics.err_begin() != diagnostics.err_end(),
        "frontend failures carry a diagnostic");
  return status == 0;
}

void CheckAnalysis(RuleCatalog &catalog) {
  constexpr auto code = R"(int sum(int n) {
    int x = 1;
    int *p = &x;
    int total = 0;
    for (int i = 0; i < n; ++i)
        total += i;
    *p = 5;
    return total + x;
}
int aliases(void) {
    int x = 1;
    int early = x;
    int *p = &x, *q = p;
    int **pp = &p;
    *pp = q;
    **pp = early;
    p = q;
    return x + *p;
}
int shadow(void) {
    int x = 1;
    { int x = 2; int *p = &x; *p = 3; }
    return x;
}
int grouped(void) { int x = 1, *p = &x; return *p; }
int values(int x) {
    int y = x++;
    int total = 0;
    if (x && ++x) total = y;
    while (x) { --x; if (x == 2) continue; break; }
    do { total += 1; } while (total < 2);
    return total;
}
int narrow(void) { short x = 1; x += 2; return x; }
int casts(void) { int *p = 0; const int *q = p; (void)q; return (short)2; }
int round_trip(void) { int x = 7; int *p = &x; int *q = &*p; return *q; }
)";
  Check(
      RunFrontend(
          catalog,
          [&](clang::Sema &sema, Source &source,
              const RuleRegistry &rules) -> llvm::Error {
            Analysis analysis(rules);
            Decls decls;
            decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
            auto unit = llvm::cantFail(analysis.AnalyzeUnit(
                sema.Context.getSourceManager().getMainFileID()));
            auto analyze = [&](const char *name) -> const FunctionAnalysis & {
              auto found =
                  std::ranges::find(unit.bodies, decls.functions.at(name),
                                    &FunctionAnalysis::function);
              Check(found != unit.bodies.end(), "analysis body exists");
              return *found;
            };
            auto value = [&](const ObjectInfo &info) {
              return unit.types.find(info.decl->getType())->second;
            };
            auto spelling = [&](const clang::Stmt *stmt) {
              return llvm::cantFail(
                         source.Read(clang::CharSourceRange::getTokenRange(
                             stmt->getSourceRange())))
                  .str();
            };
            auto object = [&](const FunctionAnalysis &result,
                              const char *name) -> const ObjectInfo & {
              auto found =
                  std::ranges::find_if(result.objects, [&](const auto &info) {
                    return info.decl->getName() == name;
                  });
              Check(found != result.objects.end(), "analysis object exists");
              return *found;
            };
            const auto &sum = analyze("sum");
            Check(sum.objects.size() == 5 &&
                      sum.expressions.conversions.empty(),
                  "function facts include parameters and loop locals");
            const auto &x = object(sum, "x"), &p = object(sum, "p");
            Check(value(x) == ValueRepresentation::Native &&
                      x.storage == ObjectStorage::Managed &&
                      value(p) == ValueRepresentation::CheckedPointer &&
                      p.storage == ObjectStorage::Direct,
                  "value representation is independent of object storage");
            Check(x.uses.size() == 2 && p.uses.size() == 1 &&
                      sum.FindObject(x.decl) == &x,
                  "declaration identity connects every direct use");
            for (auto name : {"n", "total", "i"})
              Check(value(object(sum, name)) == ValueRepresentation::Native &&
                        object(sum, name).storage == ObjectStorage::Direct,
                    "unrelated scalar declarations keep their representation");
            std::multiset<std::string> changed;
            for (const auto &access : sum.expressions.accesses)
              changed.insert(spelling(access.operation));
            Check(changed == std::multiset<std::string>{"&x", "*p = 5", "x"},
                  "mixed function changes only the required local operations");
            auto *body = clang::cast<clang::CompoundStmt>(
                decls.functions.at("sum")->getBody());
            auto statements = body->body();
            auto *loop = *std::ranges::find_if(statements, [](auto *stmt) {
              return clang::isa<clang::ForStmt>(stmt);
            });
            Check(spelling(loop) ==
                      "for (int i = 0; i < n; ++i)\n        total += i",
                  "original loop remains available without regeneration");

            const auto &aliases = analyze("aliases");
            const auto &slot = object(aliases, "p");
            Check(slot.storage == ObjectStorage::Managed &&
                      value(slot) == ValueRepresentation::CheckedPointer,
                  "addressed pointer retains both Value storage and Ptr "
                  "value facts");
            Check(object(aliases, "p").statement ==
                      object(aliases, "q").statement,
                  "shared declaration syntax is not split into independent "
                  "edits");
            Check(value(object(aliases, "early")) ==
                          ValueRepresentation::Native &&
                      object(aliases, "early").storage == ObjectStorage::Direct,
                  "a scalar read from managed storage still has native "
                  "representation");
            Check(std::ranges::any_of(aliases.expressions.accesses,
                                      [&](const auto &a) {
                                        return a.kind == AccessKind::Read &&
                                               a.path ==
                                                   AccessPath::ManagedObject &&
                                               a.place->getBeginLoc() ==
                                                   object(aliases, "early")
                                                       .decl->getInit()
                                                       ->getBeginLoc();
                                      }),
                  "taking an address later also changes earlier reads");
            Check(std::ranges::any_of(
                      aliases.expressions.accesses,
                      [&](const auto &a) {
                        return a.kind == AccessKind::Write &&
                               a.path == AccessPath::CheckedPointer &&
                               unit.types.lookup(a.place->getType()) ==
                                   ValueRepresentation::CheckedPointer &&
                               spelling(a.operation) == "*pp = q";
                      }),
                  "pointer-to-pointer write keeps its value and access "
                  "facts");
            const auto &shadow = analyze("shadow");
            Check(shadow.objects[0].decl != shadow.objects[1].decl &&
                      shadow.objects[0].storage == ObjectStorage::Direct &&
                      shadow.objects[1].storage == ObjectStorage::Managed &&
                      shadow.objects[0].uses.size() == 1 &&
                      shadow.objects[1].uses.size() == 1,
                  "same spelling in different scopes never merges "
                  "declaration identities");
            const auto &grouped = analyze("grouped");
            Check(object(grouped, "x").statement ==
                      object(grouped, "p").statement,
                  "mixed scalar and pointer declarations retain their common "
                  "statement");
            const auto &values = analyze("values");
            changed.clear();
            for (const auto &access : values.expressions.accesses) {
              Check(access.kind == AccessKind::ReadWrite &&
                        access.result_used && access.path == AccessPath::Direct,
                    "used increment result needs rewriting even with native "
                    "storage");
              changed.insert(spelling(access.operation));
            }
            Check(changed == std::multiset<std::string>{"x++", "++x"},
                  "discarded updates remain independent of consumed update "
                  "results");
            const auto &narrow = analyze("narrow");
            Check(narrow.expressions.accesses.size() == 1 &&
                      spelling(narrow.expressions.accesses[0].operation) ==
                          "x += 2",
                  "promoted compound update retains its required writeback "
                  "conversion");
            const auto &casts = analyze("casts");
            Check(casts.expressions.conversions.size() == 2,
                  "null and pointer qualifier conversions are not missed");
            const auto &round_trip = analyze("round_trip");
            Check(std::ranges::any_of(round_trip.expressions.accesses,
                                      [&](const auto &a) {
                                        return a.kind == AccessKind::Address &&
                                               a.path ==
                                                   AccessPath::CheckedPointer &&
                                               spelling(a.operation) == "&*p";
                                      }),
                  "address-of-dereference is an address operation, not a "
                  "pointee read");
            Check(std::ranges::none_of(round_trip.expressions.accesses,
                                       [&](const auto &a) {
                                         return spelling(a.operation) == "*p";
                                       }),
                  "address-of does not invent a dereference check");
            Unit other("int other(void) { return 1; }");
            Reject(analysis.Analyze(*other.decls.functions.at("other")),
                   "analysis rejects a function from another AST");
            auto again =
                llvm::cantFail(analysis.Analyze(*decls.functions.at("sum")));
            Check(again.expressions.accesses.size() ==
                          sum.expressions.accesses.size() &&
                      object(again, "x").uses.size() == x.uses.size() &&
                      !again.FindObject(object(aliases, "x").decl),
                  "repeated analysis and failed analysis do not mix function "
                  "state");
            return llvm::Error::success();
          },
          {{"analysis.c", code}}),
      "analysis uses the shared frontend and TU rules");

  {
    Unit unit("struct S { int x : 3; }; int run(struct S *s) { return s->x; }");
    RuleRegistry rules(unit.ast->getSema(), catalog);
    auto result = llvm::cantFail(
        Analysis(rules).Analyze(*unit.decls.functions.at("run")));
    Check(!result.expressions.accesses.empty(),
          "analysis records checked bit-field access");
  }

  // 没有迁入的语义明确报错，不能仅因没有改写记录就把它认作可保留的 C。
  const std::pair<const char *, const char *> unsupported[]{
      {"int run(int);", "function definition"},
      {"extern int g; int run(void) { return g; }", "definition in this input"},
      {"int run(_Atomic(int) *p) { return *p; }", "unqualified payload"},
      {"int run(int n) { int a[n][n]; return a[0][0]; }", "one-dimensional"},
      {"int f(void); int run(void) { return f(); }", "translation rule"},
      {"int f(); int run(void) { return f(1); }", "function prototype"},
      {"__attribute__((weak)) int run(void) { return 0; }",
       "function attributes"},
      {"char **run(unsigned char *volatile *p) { return (char **)p; }",
       "pointer reinterpretation"},
      {"int run(int (*f)(int)) { return ((int (*)(void))f)(); }",
       "pointer reinterpretation"},
      {"int run(void (*f)(void)) { return ((int (*)(void))f)(); }",
       "pointer reinterpretation"},
      {"int run(int x) { void *p = &&end; goto *p; end: return x; }",
       "expression"},
      {"#define X x\nint run(void) { int x = 1; int *p = &(X); return x; }",
       "macro"},
      {"#define N 1\nint run(void) { int x = N; return x; }", "macro"},
      {"void clean(int *p) {} int run(void) { int x "
       "__attribute__((cleanup(clean))) = 0; return x; }",
       "object storage"},
      {"typedef long Count; typedef Count cpp2rust_rules_sample_t0; int "
       "run(Count x) { return x; }",
       "mapped types"},
  };
  for (const auto &[code, message] : unsupported) {
    Unit unit(code);
    RuleRegistry rules(unit.ast->getSema(), catalog);
    auto result = Analysis(rules).Analyze(*unit.decls.functions.at("run"));
    Check(!result,
          "unsupported analysis must fail, not return incomplete facts");
    auto error = llvm::toString(result.takeError());
    if (error.find(message) == std::string::npos)
      llvm::errs() << "unexpected analysis error: " << error << '\n';
    Check(error.find("input.c:") != std::string::npos &&
              error.find(message) != std::string::npos,
          "analysis failure identifies the source location and missing "
          "capability");
  }
  for (const auto *code :
       {"union U { int n; int (*f)(void); }; int run(union U *u) { return "
        "u->f(); }",
        "union U { int n; int *p; }; int *run(union U *u) { return u->p; }",
        "union U { int n; int *p; }; void run(union U *u, int *p) { u->p = p; "
        "}",
        "union U { int n; int *p; }; int **run(union U *u) { return &u->p; }",
        "union U { int n; int *p; }; int run(void) { union U u = {.p = 0}; "
        "return 0; }",
        "union U { int n; int *p; }; union U run(void) { return (union U){.p = "
        "0}; }",
        "union U { int n; struct { int *p; int x; } s; }; int run(union U *u) "
        "{ return u->s.x; }"}) {
    Unit unit(code);
    RuleRegistry rules(unit.ast->getSema(), catalog);
    auto result = llvm::cantFail(
        Analysis(rules).Analyze(*unit.decls.functions.at("run")));
    Check(!result.expressions.accesses.empty() ||
              !result.expressions.initializers.empty(),
          "union pointer members use the same checked access and initializer "
          "plan");
  }
  {
    Unit unit("union U { int n; int *p; };\nunion U item = {.p = 0};");
    RuleRegistry rules(unit.ast->getSema(), catalog);
    auto result = llvm::cantFail(Analysis(rules).AnalyzeUnit(
        unit.ast->getSourceManager().getMainFileID()));
    Check(result.globals.size() == 1,
          "global union initialization accepts the available pointer codec");
  }
  {
    Unit unit("unsigned char *run(int **p) { return (unsigned char *)p; }");
    RuleRegistry rules(unit.ast->getSema(), catalog);
    auto result = llvm::cantFail(
        Analysis(rules).Analyze(*unit.decls.functions.at("run")));
    const auto &conversions = result.expressions.conversions;
    Check(conversions.size() == 1 && conversions[0].source_byte_repr &&
              conversions[0].target_byte_repr,
          "pointer storage byte views request both source and target codecs");
  }
  Unit cpp("int run() { return 0; }", true, "input.cpp");
  RuleRegistry rules(cpp.ast->getSema(), catalog);
  Reject(Analysis(rules).Analyze(*cpp.decls.functions.at("run")),
         "C++ is not silently accepted by the C analysis");
}

void CheckScalarConversion(RuleCatalog &catalog) {
  constexpr auto code = R"(int sum(int n) {
  int total = 0;
  for (int i = 0; i < n; ++i) {
    total += i;  /* keep the loop body and this comment */
  }
  return total;
}
)";
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &rules) -> llvm::Error {
              SymbolTable symbols;
              Names names(sema.Context, symbols);
              auto output = ConvertUnit(
                  rules, source,
                  sema.Context.getSourceManager().getMainFileID(), names);
              if (!output)
                return output.takeError();
              Check(*output == "#include \"rc.th\"\n_Safe " +
                                   std::string(code),
                    "scalar conversion preserves the original function body");
              return llvm::Error::success();
            },
            {{"scalar-conversion.c", code}}),
        "scalar conversion through shared frontend");
  Check(!RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &rules) -> llvm::Error {
              SymbolTable symbols;
              Names names(sema.Context, symbols);
              auto output = ConvertUnit(
                  rules, source,
                  sema.Context.getSourceManager().getMainFileID(), names);
              Check(!output, "even an empty macro expansion requires planning");
              return output.takeError();
            },
            {{"scalar-macro.c", "C2TC_EMPTY int main(void) { return 0; }"}}, {},
            {"-DC2TC_EMPTY="}),
        "an expansion with no AST node fails conversion");
}

void CheckBoundaryOutputs(RuleCatalog &catalog) {
  constexpr auto code = R"(
# 1 "stdlib.h" 1 3
long strtol(const char *, char **, int);
# 1 "boundary.c" 2
long run(const char *text, unsigned char **out, signed char **other) {
    return strtol(text, (char **)out, (int)strtol("10", (char **)other, 10));
}
)";
  Check(RunFrontend(catalog,
                    [&](clang::Sema &sema, Source &source,
                        const RuleRegistry &rules) -> llvm::Error {
                      Decls decls;
                      decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
                      Analysis analysis(rules);
                      auto result =
                          analysis.Analyze(*decls.functions.at("run"));
                      if (!result)
                        return result.takeError();
                      Check(result->expressions.boundary_uses.size() == 2,
                            "nested calls each own their boundary plan");
                      const auto &use =
                          result->expressions.boundary_uses.front();
                      const auto &nested = result->expressions.boundary_uses[1];
                      Check(use.operation != nested.operation,
                            "nested calls keep distinct boundary uses");
                      Check(result->expressions.pointer_values.size() == 4,
                            "boundary casts request the ordinary "
                            "forward/reverse value conversions");
                      return llvm::Error::success();
                    },
                    {{"boundary.c", code}}),
        "boundary output analysis");
}

void CheckBoundaryContracts() {
  namespace protocols = cpp2rust::protocols;
  TemporaryRules temporary;
  const auto path = temporary.root / "boundary.json";
  auto contract = [](const std::string &name, const std::string &condition) {
    return "{\"contracts\":[{\"symbol\":\"" + name + R"(","params":[
      {"index":0,"kind":"pointer","access":"in"},
      {"index":1,"kind":"pointer","access":"inout","ownership":"interior",
       "tied_to":0,"write_if":)" +
           condition + "}]}]}";
  };
  Unit unit(R"(
    int update(const int *, const int **);
    void no_result(const int *, const int **);
    double floating_result(const int *, const int **);
    int scalar_slot(const int *, int *);
  )");
  for (const auto *name :
       {"update", "no_result", "floating_result", "scalar_slot"}) {
    Write(path, contract(name, R"({"op":"==","value":0})"));
    auto table = protocols::ContractTable::LoadFile(path.string());
    Check(bool(table), "read boundary write condition");
    std::string error;
    auto plan =
        protocols::PlanBoundary(*unit.decls.functions.at(name), *table, error);
    Check(bool(plan) == (std::string_view(name) == "update"),
          "write condition requires an integer result and a pointer slot");
    if (!plan)
      Check(!error.empty(), "unsupported conditional ABI reports its reason");
  }
  for (const auto *condition : {R"({"op":"=","value":0})", R"({"op":"=="})",
                                R"({"op":"==","value":"0"})", "true"}) {
    Write(path, contract("update", condition));
    Reject(protocols::ContractTable::LoadFile(path.string()),
           "malformed write_if must not become unconditional output");
  }
}

void CheckSystemInline(RuleCatalog &catalog) {
  constexpr auto code = R"(
#include <library.h>
int run(int n) {
    int (*fn)(int) = library_scalar;
    return library_scalar(n) + fn(n);
}
void *unknown(void *p) { return library_pointer(p); }
)";
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &,
                const RuleRegistry &rules) -> llvm::Error {
              Decls decls;
              decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
              Analysis analysis(rules);
              auto result = analysis.Analyze(*decls.functions.at("run"));
              if (!result)
                return result.takeError();
              Check(result->expressions.boundary_uses.size() == 2,
                    "system inline calls and function values share boundary "
                    "planning");
              Reject(
                  analysis.Analyze(*decls.functions.at("unknown")),
                  "system inline definitions do not infer pointer contracts");
              return llvm::Error::success();
            },
            {{"inline.c", code}}, {{"tool-system/library.h", R"(
static inline int library_scalar(int x) { return x + 1; }
static inline void *library_pointer(void *p) { return p; }
)"}}),
        "system inline boundary analysis");
}

void CheckPreprocessor(RuleCatalog &catalog) {
  constexpr auto code = R"(#define VALUE 7
#include "visibility.h"
#include "scope.h"
#if 0
#pragma pack(1)
#pragma GCC visibility pop
#endif
int exposed(void) { return VALUE; }
int exposed_global = VALUE;
#pragma GCC visibility pop
int hidden(void) { return VALUE; }
int hidden_global = VALUE;
)";
  const clang::tooling::FileContentMappings headers{
      {"visibility.h", "#pragma GCC visibility push(default)\n"},
      {"scope.h", R"(#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma GCC visibility push(hidden)
int header_hidden(void) { int unused; return VALUE; }
#pragma GCC visibility pop
#pragma clang diagnostic pop
)"}};
  std::unique_ptr<clang::syntax::TokenCollector> collector;
  auto prepare = [&](clang::Preprocessor &pp) {
    collector = std::make_unique<clang::syntax::TokenCollector>(pp);
  };
  TokenDigest digest;
  std::string normalized;
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &) -> llvm::Error {
              auto tokens = std::move(*collector).consume();
              digest =
                  ExpandedTokenDigest(tokens, RulesLoader::kRuleBufferName);
              auto text = source.NormalizePreprocessor(
                  sema.getSourceManager().getMainFileID(), tokens);
              if (!text)
                return text.takeError();
              normalized = std::move(*text);
              Check(normalized.find("#pragma pack") == std::string::npos,
                    "inactive unsupported pragmas are discarded");
              return llvm::Error::success();
            },
            {{"pragma.c", code}}, headers,
            {"-fvisibility=hidden", "-Wunused-variable", "-Werror"}, prepare),
        "normalize active pragmas from user headers");
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &rules) -> llvm::Error {
              auto tokens = std::move(*collector).consume();
              Check(ExpandedTokenDigest(tokens, RulesLoader::kRuleBufferName) ==
                        digest,
                    "pragma preservation keeps expanded tokens stable");
              Decls decls;
              decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
              Check(decls.functions.at("exposed")->getVisibility() ==
                            clang::DefaultVisibility &&
                        decls.functions.at("hidden")->getVisibility() ==
                            clang::HiddenVisibility &&
                        decls.functions.at("header_hidden")->getVisibility() ==
                            clang::HiddenVisibility,
                    "nested visibility scopes survive normalization");
              Check(decls.vars.at("exposed_global")->getVisibility() ==
                            clang::DefaultVisibility &&
                        decls.vars.at("hidden_global")->getVisibility() ==
                            clang::HiddenVisibility,
                    "global variables retain pragma visibility");
              SymbolTable symbols;
              Names names(sema.Context, symbols);
              auto output =
                  ConvertUnit(rules, source,
                              sema.getSourceManager().getMainFileID(), names);
              if (!output)
                return output.takeError();
              Check(output->find("#pragma GCC visibility push(default)") !=
                            std::string::npos &&
                        output->find("#pragma clang diagnostic ignored") !=
                            std::string::npos,
                    "conversion retains supported pragma text");
              return llvm::Error::success();
            },
            {{"pragma.c", normalized}}, {},
            {"-fvisibility=hidden", "-Wunused-variable", "-Werror"}, prepare),
        "normalized pragmas preserve visibility and diagnostics");
  for (const auto *push : {"", "#pragma GCC diagnostic push\n"}) {
    std::string combined;
    const std::string first =
        std::string(push) +
        R"(#pragma clang diagnostic ignored "-Wunused-variable"
#pragma GCC visibility push(default)
int first(void) { int unused; return 1; }
)";
    Check(RunFrontend(
              catalog,
              [&](clang::Sema &sema, Source &source,
                  const RuleRegistry &) -> llvm::Error {
                auto main = sema.getSourceManager().getMainFileID();
                auto text = source.Apply(main, {});
                if (!text)
                  return text.takeError();
                auto isolated = source.IsolatePragmas(main, std::move(*text));
                if (!isolated)
                  return isolated.takeError();
                combined += *isolated + "\n";
                return llvm::Error::success();
              },
              {{"first.c", first},
               {"second.c", "int second(void) { return 2; }"}},
              {}, {"-fvisibility=hidden", "-Wunused-variable", "-Werror"}),
          "isolate TU pragmas with and without an explicit diagnostic push");
    auto check_visibility = [](clang::Sema &sema, Source &,
                               const RuleRegistry &) -> llvm::Error {
      Decls decls;
      decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
      Check(decls.functions.at("first")->getVisibility() ==
                    clang::DefaultVisibility &&
                decls.functions.at("second")->getVisibility() ==
                    clang::HiddenVisibility,
            "an unclosed visibility push does not leak into another TU");
      return llvm::Error::success();
    };
    Check(RunFrontend(catalog, check_visibility, {{"combined.c", combined}}, {},
                      {"-fvisibility=hidden", "-Wunused-variable", "-Werror"}),
          "combined source preserves each TU's visibility and diagnostics");
    Check(!RunFrontend(
              catalog, check_visibility,
              {{"combined.c",
                combined + "\nint probe(void) { int unused; return 0; }"}},
              {}, {"-Wunused-variable", "-Werror"}),
          "diagnostic suppression ends at the TU boundary");
  }
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &) -> llvm::Error {
              auto tokens = std::move(*collector).consume();
              auto text = source.NormalizePreprocessor(
                  sema.getSourceManager().getMainFileID(), tokens);
              Check(!text,
                    "active layout pragmas still require explicit support");
              llvm::consumeError(text.takeError());
              return llvm::Error::success();
            },
            {{"pack.c", "#pragma pack(1)\nstruct S { char x; int y; };"}}, {},
            {}, prepare),
        "unsupported active pragma is not silently dropped");
  Check(
      RunFrontend(
          catalog,
          [&](clang::Sema &sema, Source &source,
              const RuleRegistry &rules) -> llvm::Error {
            SymbolTable symbols;
            Names names(sema.Context, symbols);
            auto output = ConvertUnit(
                rules, source, sema.getSourceManager().getMainFileID(), names);
            Check(!output, "a declaration rewrite must not swallow a pragma");
            Check(llvm::toString(output.takeError()).find("preserved pragma") !=
                      std::string::npos,
                  "an embedded pragma reports its preservation boundary");
            return llvm::Error::success();
          },
          {{"embedded.c", R"(int f(void) {
int *p =
#pragma GCC diagnostic ignored "-Wunused-variable"
0;
return p == 0;
})"}}),
      "unsupported pragma position is not silently dropped");
}

void CheckFrontend(RuleCatalog &catalog) {
  constexpr auto original = R"(#define FIELD first
#include "repeat.h"
#undef FIELD
#define FIELD second
#include "repeat.h"
#include <api.h>
#include "system_pragma.h"
int main(void) {
    int probe /* 保留 */ = 1;
    return library_call(probe + first + second);
} // no final newline)";
  constexpr auto expected = R"(#define FIELD first
#include "repeat.h"
#undef FIELD
#define FIELD second
#include "repeat.h"
#include <api.h>
#include "system_pragma.h"
int main(void) {
    int probe /* 保留 */ = 123;
    return library_call(probe + first + second);
} // no final newline)";
  constexpr auto header = "int FIELD = 7;\n";
  const clang::tooling::FileContentMappings headers{
      {"repeat.h", header},
      {"system_pragma.h", "#pragma GCC system_header\nint pragma_value;\n"},
      {"tool-system/api.h", "int library_call(int);\nint system_value;\n"}};

  std::string frontend_output;
  auto process = [&](clang::Sema &sema, Source &source,
                     const RuleRegistry &rules) -> llvm::Error {
    auto &sm = sema.getSourceManager();
    auto main = sm.getMainFileID();
    Check(llvm::cantFail(source.Apply(main, {})) == original,
          "real frontend preserves original bytes and excludes its appended "
          "pragma");
    Decls decls;
    decls.TraverseDecl(sema.Context.getTranslationUnitDecl());
    auto range = [&](const char *name) {
      return clang::CharSourceRange::getTokenRange(
          decls.vars.at(name)->getInit()->getSourceRange());
    };
    auto first = sm.getFileID(range("first").getBegin());
    auto second = sm.getFileID(range("second").getBegin());
    Check(first != second, "frontend tracks both inclusions of one header");
    Check(llvm::cantFail(source.Apply(first, {{range("first"), "9"}})) ==
                  "int FIELD = 9;\n" &&
              llvm::cantFail(source.Apply(second, {})) == header,
          "frontend registers user header instances independently");
    auto system = sm.getFileID(decls.vars.at("system_value")->getLocation());
    Reject(source.Apply(system, {}), "system header is not registered");
    auto pragma = sm.getFileID(decls.vars.at("pragma_value")->getLocation());
    Reject(source.Apply(pragma, {}), "pragma system header is not registered");

    Check(decls.calls.size() == 2, "pragma injected exactly one matching rule");
    auto [rule, args] = rules.Search(decls.calls.front());
    Check(rule && args.empty() &&
              std::get<TranslationRule::TextFragment>(rule->body[0]).text ==
                  "UpdatedChecked",
          "frontend provides the checked rule match");
    auto injected = sm.getFileID(decls.calls.back()->getBeginLoc());
    Check(sm.isInSystemHeader(decls.calls.back()->getBeginLoc()),
          "injected rule origin");
    Reject(source.Apply(injected, {}),
           "injected rule buffer is not registered");
    auto rewritten = source.Apply(main, {{range("probe"), "123"}});
    if (!rewritten)
      return rewritten.takeError();
    frontend_output = std::move(*rewritten);
    return llvm::Error::success();
  };
  Check(RunFrontend(catalog, process, {{"frontend.c", original}}, headers),
        "real frontend parses user input, loads rules and runs source edits");
  Check(frontend_output == expected,
        "only the selected initializer changes end to end");

  // 同一个任务连续解析多个输入，输出字符串在 AST 销毁后仍可使用。
  const clang::tooling::FileContentMappings inputs{
      {"first.c", "/* 中文 */\r\nint first = 1;"},
      {"second.c", "int second = 2;\n"},
      {"empty.c", ""}};
  std::unordered_map<std::string, std::string> outputs;
  Check(RunFrontend(
            catalog,
            [&](clang::Sema &sema, Source &source,
                const RuleRegistry &) -> llvm::Error {
              auto &sm = sema.getSourceManager();
              auto file = sm.getMainFileID();
              auto result = source.Apply(file, {});
              if (!result)
                return result.takeError();
              auto name =
                  fs::path(
                      sm.getBufferName(sm.getLocForStartOfFile(file)).str())
                      .filename()
                      .string();
              outputs[name] = std::move(*result);
              return llvm::Error::success();
            },
            inputs),
        "factory creates independent frontends");
  Check(outputs.size() == inputs.size(), "all inputs reached the processor");
  for (const auto &[name, code] : inputs)
    Check(outputs.at(name) == code,
          "no cross-file state or appended source in output");

  bool called = false;
  auto observe = [&](clang::Sema &, Source &, const RuleRegistry &) {
    called = true;
    return llvm::Error::success();
  };
  Check(!RunFrontend(catalog, observe, {{"invalid.c", "int x = ;"}}) && !called,
        "parse failure does not invoke the processor");
  Check(!RunFrontend(catalog, {}, {{"no_processor.c", "int x;"}}),
        "frontend cannot silently succeed without a processor");
  Check(!RunFrontend(catalog,
                     [](clang::Sema &, Source &, const RuleRegistry &) {
                       return llvm::createStringError(
                           llvm::inconvertibleErrorCode(),
                           "intentional processor failure");
                     },
                     {{"processor_error.c", "int x;"}}),
        "processor error fails the frontend");

  std::string output = "unpublished";
  Check(!RunFrontend(catalog,
                     [&](clang::Sema &sema, Source &source,
                         const RuleRegistry &) -> llvm::Error {
                       auto result =
                           source.Apply(sema.getSourceManager().getMainFileID(),
                                        {{{}, "invalid"}});
                       if (!result)
                         return result.takeError();
                       output = std::move(*result);
                       return llvm::Error::success();
                     },
                     {{"edit_error.c", "int x;"}}) &&
            output == "unpublished",
        "invalid edit fails without publishing rewritten text");

  TemporaryRules bad;
  WriteRules(bad.root, "Bad");
  Write(bad.root / "index/c.json", R"({"common":"","rules":{"library_call":[
    {"dir":"sample","name":"f0","text":"int f0(int x) { return ; invalid }\n"}]}})");
  RuleCatalog broken(bad.root / "index", bad.root / "target");
  Check(!RunFrontend(broken, observe, {{"bad_rule.c", original}}, headers) &&
            !called,
        "invalid injected rule prevents processing");
}
} // namespace

int main() {
  TemporaryRules temp;
  auto a_dir = temp.root / "a", b_dir = temp.root / "b";
  WriteRules(a_dir, "A");
  WriteRules(b_dir, "B");
  RuleCatalog a(a_dir / "index", a_dir / "target");
  RuleCatalog b(b_dir / "index", b_dir / "target");
  Unit unit_a(kC), unit_b(kC);
  RuleRegistry checked_a(unit_a.ast->getSema(), a);
  RuleRegistry checked_b(unit_b.ast->getSema(), b);
  CheckMatch(checked_b, unit_b, "BChecked");
  CheckMatch(checked_a, unit_a, "AChecked");
  auto raw_dir = temp.root / "raw";
  WriteRules(raw_dir, "Fallback");
  fs::remove(raw_dir / "target/sample/ir_refcount.json");
  RuleCatalog fallback(raw_dir / "index", raw_dir / "target");
  RuleRegistry fallback_rules(unit_a.ast->getSema(), fallback);
  CheckMatch(fallback_rules, unit_a, "FallbackRaw");

  BoxedVars boxed(checked_a);
  Check(boxed.contains(unit_a.decls.vars.at("addressed")),
        "addressed scalar is boxed");
  for (auto name : {"n", "plain", "p", "values", "handle"})
    Check(!boxed.contains(unit_a.decls.vars.at(name)),
          "unboxed values keep their storage");

  SymbolTable symbols_a, symbols_b;
  Names names_a(unit_a.ast->getASTContext(), symbols_a);
  Names names_b(unit_b.ast->getASTContext(), symbols_b);
  Check(names_a.GetName(unit_a.decls.vars.at("warm")) == "warm",
        "source names keep their spelling");
  Check(names_a.GetName(unit_a.decls.vars.at("cold")) == "cold",
        "private names do not need numeric suffixes in a single unit");
  Check(names_b.GetName(unit_b.decls.vars.at("cold")) == "cold",
        "independent tasks keep source names");
  Printer printer(names_a);
  Check(printer.ToString(unit_a.ast->getASTContext().IntTy) == "int",
        "scalar printer");
  Check(TargetIdentifier("operator") == "operator_", "target keyword escaping");
  Check(TargetIdentifier("c2tc_ptr_storage_address") ==
            "c2tc_ptr_storage_address_",
        "runtime helper names are reserved");
  for (auto name :
       {"c2tc_checked_offset", "c2tc_missing_return", "c2tc_value_write",
        "c2tc_value_postfix_inc_owned", "refcount_memcpy", "safe_malloc",
        "option_unwrap", "safe_swap"})
    Check(IsRuntimeFunction(name) &&
              TargetIdentifier(name) == std::string(name) + "_",
          "runtime functions share the identifier table");
  for (auto name :
       {"assert", "C2TC_WITH_MUT", "C2TCByteProvenance", "RcSlot", "c2tc_read_context"})
    Check(!IsRuntimeFunction(name) &&
              TargetIdentifier(name) == std::string(name) + "_",
          "runtime macros, types and globals are not functions");
  Check(TargetIdentifier("c2tc_checked_offset_") == "c2tc_checked_offset__" &&
            TargetIdentifier("c2tc_score") == "c2tc_score",
        "only runtime names and their underscore suffixes are escaped");
  {
    UnitComposition composition({"example.c", "support.c"});
    UnitInterface interface;
    interface.identifiers = {"example_read", "Example_read"};
    Check(!composition.Add(0, interface), "reserve source identifiers");
    Check(composition.LocalName(0, "Example_copy") == "example_copy",
          "module prefix appears once");
    Check(composition.LocalName(0, "Example_read") == "example_read_2",
          "folded prefix still respects reserved names");
    Check(composition.LocalName(1, "Example_read") == "support_Example_read",
          "internal names remain isolated by module");
  }

  {
    Unit cpp(R"(
# 1 "library.hpp" 1 3
template<class T> T library_call(T);
template<class T> struct Box {};
# 1 "input.cpp" 2
namespace cpp2rust_rules { namespace cpp2rust_rules_sample {
template<class T1> T1 f0(T1 x) { return library_call(x); }
template<class T1> using t0 = Box<T1>;
}}
void mutate(int &);
static int cold;
int run() { Box<int> box; int aliased = 1; int plain = 2;
            mutate(aliased); return library_call(plain); }
)",
             true, "input.cpp");
    RuleRegistry rules(cpp.ast->getSema(), b);
    auto [rule, args] = rules.Search(cpp.decls.calls.back());
    Check(rule && args.size() == 1 && args[0].getAsType()->isIntegerType(),
          "C++ expression template bindings");
    auto [type, type_args] = rules.Search(cpp.decls.vars.at("box")->getType());
    Check(type && type_args.size() == 1 &&
              type_args[0].getAsType()->isIntegerType(),
          "C++ type template bindings");
    Names cpp_names(cpp.ast->getASTContext(), symbols_a);
    Check(cpp_names.GetID(cpp.decls.vars.at("cold")) !=
              names_a.GetID(unit_a.decls.vars.at("cold")),
          "internal identities in different files stay distinct");
  }
  // Destroying another Sema must not invalidate the live TU.
  CheckMatch(checked_a, unit_a, "AChecked");
  Check(names_a.GetName(unit_a.decls.vars.at("cold")) == "cold",
        "live name context");

  Check(a.SourceIndex(true).getString("common").value_or("") == "A",
        "first source index");
  Check(b.SourceIndex(true).getString("common").value_or("") == "B",
        "independent source index");
  WriteRules(a_dir, "Updated");
  RuleCatalog next(a_dir / "index", a_dir / "target");
  RuleRegistry refreshed(unit_a.ast->getSema(), next);
  CheckMatch(refreshed, unit_a, "UpdatedChecked");
  CheckMatch(checked_a, unit_a, "AChecked");
  Check(next.SourceIndex(true).getString("common").value_or("") == "Updated" &&
            a.SourceIndex(true).getString("common").value_or("") == "A",
        "task file snapshots are isolated");

  CheckFrontend(next);
  CheckAnalysis(next);
  CheckPreprocessor(next);
  CheckScalarConversion(next);
  CheckBoundaryOutputs(next);
  CheckBoundaryContracts();
  CheckSystemInline(next);
  llvm::outs() << "converter2: task/TU isolation, C/C++ matching, storage, "
                  "names, frontend, source edits and local analysis: PASS\n";
}
