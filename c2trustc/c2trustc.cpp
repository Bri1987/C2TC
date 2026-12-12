// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/Format/Format.h>
#include <clang/Lex/Lexer.h>
#include <clang/Tooling/Core/Replacement.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <limits.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include <llvm/Config/llvm-config.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/Error.h>

#include "c2trustc_lib.h"
#include "converter2/support.h"
#include "logging.h"

namespace fs = std::filesystem;

namespace {
llvm::cl::OptionCategory c2trustc_cmdargs("c2trustc options");

llvm::cl::opt<bool> Verbose("verbose", llvm::cl::desc("Enable verbose logging"),
                            llvm::cl::init(false),
                            llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string>
    CcFile("file", llvm::cl::desc("Path to a C source or header"),
           llvm::cl::value_desc("file.c or file.h"),
           llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string>
    BuildDir("dir",
             llvm::cl::desc("Directory that contains compile_commands.json"),
             llvm::cl::value_desc("dir"), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string>
    OutputFile("o", llvm::cl::desc("Path to the output source file"),
               llvm::cl::value_desc("output"), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string> OutputDir(
    "out-dir",
    llvm::cl::desc("Write one TrustC file per project source and header"),
    llvm::cl::value_desc("dir"), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string> AllFiles(
    "all-files",
    llvm::cl::desc("Translate and report on all .c and .h files under a source "
                   "root"),
    llvm::cl::value_desc("source-root"), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<bool>
    Pretty("pretty", llvm::cl::desc("Format generated TrustC for reading"),
           llvm::cl::init(false), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<bool>
    SourceLines("source-lines",
                llvm::cl::desc("Emit #line directives for checked accesses"),
                llvm::cl::init(false), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string>
    Model("model",
          llvm::cl::desc(
              "Name of the translation model (unsafe, refcount [default])"),
          llvm::cl::value_desc("model"), llvm::cl::init("refcount"),
          llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::opt<std::string>
    RulesDir("rules",
             llvm::cl::desc("Directory where translation rules are located"),
             llvm::cl::value_desc("rules"), llvm::cl::cat(c2trustc_cmdargs));

llvm::cl::list<std::string>
    CFlags("cflags", llvm::cl::desc("Additional C compiler flags"),
           llvm::cl::value_desc("cflags"), llvm::cl::ZeroOrMore,
           llvm::cl::cat(c2trustc_cmdargs));

} // namespace

// Get the directory of the running executable
static fs::path GetExecutableDir() {
#if defined(_WIN32)
  char path[MAX_PATH];
  GetModuleFileNameA(NULL, path, MAX_PATH);
  return fs::path(path).parent_path();
#elif defined(__linux__)
  char path[PATH_MAX];
  ssize_t count = readlink("/proc/self/exe", path, PATH_MAX);
  return fs::path(std::string_view(path, std::max((ssize_t)0, count)))
      .parent_path();
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size); // get path length
  std::vector<char> buffer(size);
  _NSGetExecutablePath(buffer.data(), &size);
  return fs::path(buffer.data()).parent_path();
#endif
  return ".";
}

static bool HasIRFiles(const fs::path &dir) {
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(dir, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_directory()) {
      continue;
    }
    const auto &p = it->path();
    if (fs::exists(p / "ir_unsafe.json") ||
        fs::exists(p / "ir_refcount.json")) {
      return true;
    }
  }
  return false;
}

static bool ResolveRulesDir() {
  const auto configured = cpp2rust::DefaultRulesDirectory();
  std::array<fs::path, 2> candidates = {
      configured, GetExecutableDir().parent_path() / configured.filename()};

  for (const auto &dir : candidates) {
    if (fs::exists(dir) && fs::is_directory(dir) && HasIRFiles(dir)) {
      RulesDir = fs::canonical(dir).string();
      llvm::errs() << "Using rules directory: " << RulesDir << '\n';
      return true;
    }
  }
  return false;
}

static bool HasUnbuiltRules(const fs::path &dir) {
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(dir, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    auto name = it->path().filename().string();
    for (auto model : {"unsafe", "refcount"})
      if (name == std::string("bindings_") + model + ".tc" &&
          !fs::exists(it->path().parent_path() /
                      (std::string("ir_") + model + ".json")))
        return true;
  }
  return false;
}

static std::string SetSourceLines(const std::string &code,
                                  const fs::path &output,
                                  const cpp2rust::SourceLineFiles &sources) {
  struct Position {
    unsigned line;
    unsigned file;
  };
  struct Edit {
    size_t offset;
    unsigned length;
    std::optional<Position> position;
  };
  std::vector<Edit> edits;
  std::vector<Position> scopes;
  const auto text = llvm::StringRef(code);
  clang::LangOptions language;
  language.LineComment = true;
  const auto start = clang::SourceLocation::getFromRawEncoding(1);
  clang::Lexer lexer(start, language, code.data(), code.data(),
                     code.data() + code.size());
  lexer.SetCommentRetentionState(true);
  unsigned depth = 0, macro_depth = 0;
  bool argument_list_name = false;
  std::optional<size_t> mapped, argument_mapping;
  clang::Token token;
  while (true) {
    lexer.LexFromRawLexer(token);
    if (token.is(clang::tok::eof))
      break;
    const auto offset =
        token.getLocation().getRawEncoding() - start.getRawEncoding();
    if (token.is(clang::tok::comment)) {
      auto comment = text.substr(offset, token.getLength());
      if (!comment.consume_front(sources.marker))
        continue;
      size_t begin = offset, end = offset + token.getLength();
      auto newline = text.take_front(offset).find_last_of("\r\n");
      size_t line_start = newline == llvm::StringRef::npos ? 0 : newline + 1;
      if (text.slice(line_start, offset).trim().empty()) {
        begin = line_start;
        if (end < text.size() && text[end] == '\r')
          ++end;
        if (end < text.size() && text[end] == '\n')
          ++end;
      }
      edits.push_back(
          {begin, static_cast<unsigned>(end - begin), std::nullopt});
      comment = comment.trim();
      if (comment == "end") {
        if (!scopes.empty())
          scopes.pop_back();
      } else {
        auto [line_text, file_text] = comment.split(' ');
        Position position{};
        if (!line_text.getAsInteger(10, position.line) && position.line != 0 &&
            !file_text.trim().getAsInteger(10, position.file) &&
            position.file < sources.paths.size()) {
          scopes.push_back(position);
          // A nested check may fail before the enclosing call. If we cannot
          // mark it inside the arguments, keep the entire call in the .tc.
          if (argument_mapping) {
            edits[*argument_mapping].position.reset();
            argument_mapping.reset();
            mapped.reset();
          }
        }
      }
      continue;
    }

    // Re-anchor the formatted lines of a rewrite. A macro's arguments
    // inherit its invocation location; directives inside them are unsafe.
    const bool begins_arguments =
        token.is(clang::tok::l_paren) && argument_list_name;
    if (token.isAtStartOfLine() && macro_depth == 0 && !begins_arguments &&
        token.isNot(clang::tok::hash) && (mapped || !scopes.empty())) {
      auto newline = text.take_front(offset).find_last_of("\r\n");
      size_t line_start = newline == llvm::StringRef::npos ? 0 : newline + 1;
      if (edits.empty() ||
          line_start >= edits.back().offset + edits.back().length) {
        edits.push_back(
            {line_start, 0,
             scopes.empty() ? std::nullopt : std::optional(scopes.back())});
        mapped =
            scopes.empty() ? std::nullopt : std::optional(edits.size() - 1);
      }
    }
    if (token.is(clang::tok::l_paren)) {
      ++depth;
      if (begins_arguments && macro_depth == 0) {
        macro_depth = depth;
        argument_mapping = mapped;
      }
    } else if (token.is(clang::tok::r_paren) && depth != 0) {
      if (depth == macro_depth) {
        macro_depth = 0;
        argument_mapping.reset();
      }
      --depth;
    }
    const auto name = token.is(clang::tok::raw_identifier)
                          ? token.getRawIdentifier()
                          : llvm::StringRef();
    // Inferred runtime calls have no <T> before '('. Their arguments
    // can still carry independent source locations, unlike macro arguments.
    argument_list_name = !name.empty() && name != "return" && name != "if" &&
                         name != "while" && name != "for" && name != "switch" &&
                         !cpp2rust::converter2::IsRuntimeFunction(name);
  }

  const auto output_name = clang::Lexer::Stringify(output.string());
  std::string result;
  size_t cursor = 0;
  unsigned physical_line = 1;
  std::optional<unsigned> current_source;
  for (const auto &edit : edits) {
    auto chunk = text.slice(cursor, edit.offset);
    result += chunk;
    physical_line += chunk.count('\n');
    for (size_t offset = chunk.find('\r'); offset != llvm::StringRef::npos;
         offset = chunk.find('\r', offset + 1))
      if (offset + 1 == chunk.size() || chunk[offset + 1] != '\n')
        ++physical_line;
    if (edit.length == 0) {
      const unsigned line =
          edit.position ? edit.position->line : physical_line + 1;
      result += "#line ";
      result += std::to_string(line);
      if (!edit.position || current_source != edit.position->file) {
        result += " \"";
        if (edit.position)
          result += clang::Lexer::Stringify(sources.paths[edit.position->file]);
        else
          result += output_name;
        result += '"';
      }
      current_source =
          edit.position ? std::optional(edit.position->file) : std::nullopt;
      result += '\n';
      ++physical_line;
    }
    cursor = edit.offset + edit.length;
  }
  result.append(code, cursor);
  return result;
}

static bool WriteOutput(const fs::path &path, std::string code, bool format,
                        const cpp2rust::SourceLineFiles &source_lines) {
  if (format) {
    auto style = clang::format::getLLVMStyle();
    style.ColumnLimit = 120;
#if LLVM_VERSION_MAJOR == 15
    style.AlignAfterOpenBracket = clang::format::FormatStyle::BAS_DontAlign;
    style.SortIncludes = clang::format::FormatStyle::SI_Never;
#else
    style.AlignAfterOpenBracket = false;
    style.SortIncludes.Enabled = false;
#endif
    // Expression scopes expand to if (1), including inside GNU expressions.
    style.IfMacros.push_back("C2TC_EXPR_SCOPE");
    auto replacements = clang::format::reformat(
        style, code, {clang::tooling::Range(0, code.size())}, "output.cpp");
    auto formatted = clang::tooling::applyAllReplacements(code, replacements);
    if (!formatted) {
      llvm::errs() << "ERROR: failed to format output: "
                   << llvm::toString(formatted.takeError()) << '\n';
      return false;
    }
    code = std::move(*formatted);
  }

  const auto output = fs::absolute(path);
  if (!source_lines.marker.empty() &&
      llvm::StringRef(code).contains(source_lines.marker))
    code = SetSourceLines(code, output, source_lines);

  if (auto error =
          llvm::writeToOutput(output.string(), [&](llvm::raw_ostream &out) {
            out << code;
            return llvm::Error::success();
          })) {
    llvm::errs() << "ERROR: " << path.string() << ": "
                 << llvm::toString(std::move(error)) << '\n';
    return false;
  }
  return true;
}

int main(int argc, char *argv[]) {
  llvm::cl::HideUnrelatedOptions(c2trustc_cmdargs);
  llvm::cl::ParseCommandLineOptions(argc, argv);

  cpp2rust::SetVerbose(Verbose);

  if (CcFile.empty() && BuildDir.empty()) {
    llvm::errs() << "ERROR: please provide either --file or --dir\n";
    return EXIT_FAILURE;
  }

  if (!CcFile.empty() && !BuildDir.empty()) {
    llvm::errs() << "ERROR: please provide only one of --file or --dir\n";
    return EXIT_FAILURE;
  }

  if (!BuildDir.empty() && !CFlags.empty()) {
    llvm::errs() << "ERROR: can't combine --dir with --cflags\n";
    return EXIT_FAILURE;
  }

  if (BuildDir.empty() && !CcFile.getValue().ends_with(".c") &&
      !CcFile.getValue().ends_with(".h")) {
    llvm::errs() << "ERROR: [C2TC-UNSUPPORTED] Input must be C source.\n";
    return EXIT_FAILURE;
  }
  auto model = cpp2rust::Model::kRefCount;
  if (Model == "refcount") {
    // ok
  } else if (Model == "unsafe") {
    model = cpp2rust::Model::kUnsafe;
  } else {
    llvm::errs() << "ERROR: unknown model: " << Model << '\n';
    return EXIT_FAILURE;
  }

  std::string cc_code;
  if (!CcFile.empty()) {
    std::ifstream file(CcFile, std::ios::binary);
    if (!file) {
      llvm::errs() << "ERROR: failed to open " << CcFile << '\n';
      return EXIT_FAILURE;
    }
    cc_code = {std::istreambuf_iterator<char>(file),
               std::istreambuf_iterator<char>()};
  }

  const bool preserve_c = model == cpp2rust::Model::kUnsafe;
  if (OutputFile.empty() == OutputDir.empty()) {
    llvm::errs() << "ERROR: provide exactly one of --o or --out-dir\n";
    return EXIT_FAILURE;
  }
  if (!OutputDir.empty() && (BuildDir.empty() || preserve_c)) {
    llvm::errs() << "ERROR: --out-dir requires --dir and the refcount model\n";
    return EXIT_FAILURE;
  }
  if (AllFiles.getNumOccurrences() != 0 &&
      (AllFiles.empty() || BuildDir.empty() || OutputDir.empty() || preserve_c)) {
    llvm::errs() << "ERROR: --all-files requires a source root, --dir and "
                    "--out-dir in the refcount model\n";
    return EXIT_FAILURE;
  }
  if (!preserve_c && BuildDir.empty() && cc_code.empty()) {
    llvm::errs() << "ERROR: empty source file\n";
    return EXIT_FAILURE;
  }
  std::vector<std::string_view> cxx_flags(CFlags.begin(), CFlags.end());

  if (!preserve_c && RulesDir.empty()) {
    if (!ResolveRulesDir()) {
      llvm::errs() << "ERROR: No built translation rules were found. Set "
                      "--rules to the built rules directory.\n";
      return EXIT_FAILURE;
    }
  }
  // ClangTool changes directory for each compile command.
  if (!RulesDir.empty())
    RulesDir = fs::absolute(RulesDir.getValue()).lexically_normal().string();
  if (!preserve_c && HasUnbuiltRules(RulesDir.getValue())) {
    llvm::errs() << "ERROR: rules directory contains unbuilt bindings; use "
                 << cpp2rust::DefaultRulesDirectory().string() << '\n';
    return EXIT_FAILURE;
  }

  cpp2rust::SourceLineFiles source_lines;
  auto *locations = SourceLines && !preserve_c ? &source_lines : nullptr;
  if (!OutputDir.empty()) {
    cpp2rust::ProjectTranslation result;
    if (AllFiles.empty()) {
      auto outputs = cpp2rust::TranspileFiles(BuildDir, RulesDir, locations);
      if (!outputs) {
        llvm::errs() << "ERROR: " << llvm::toString(outputs.takeError()) << '\n';
        return EXIT_FAILURE;
      }
      result.outputs = std::move(*outputs);
    } else {
      auto project = cpp2rust::TranspileAllFiles(
          BuildDir, AllFiles.getValue(), OutputDir.getValue(), RulesDir,
          locations);
      if (!project) {
        llvm::errs() << "ERROR: " << llvm::toString(project.takeError()) << '\n';
        return EXIT_FAILURE;
      }
      result = std::move(*project);
      for (const auto &[file, reason] : result.failures)
        llvm::errs() << "ERROR: " << file.string() << ": " << reason << '\n';
    }
    for (auto &[name, code] : result.outputs) {
      auto path = fs::path(OutputDir.getValue()) / name;
      std::error_code error;
      fs::create_directories(path.parent_path(), error);
      if (error) {
        llvm::errs() << "ERROR: " << path.string() << ": " << error.message()
                     << '\n';
        return EXIT_FAILURE;
      }
      if (!WriteOutput(path, std::move(code), Pretty, source_lines))
        return EXIT_FAILURE;
    }
    if (!AllFiles.empty())
      llvm::errs() << "--all-files: " << result.translated << " translated, "
                   << result.failures.size() << " failed\n";
    return result.failures.empty() ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  auto target_code =
      BuildDir.empty()
          ? cpp2rust::TranspileSrc(cc_code, model, cxx_flags, RulesDir, CcFile,
                                   locations)
          : cpp2rust::TranspileDir(BuildDir, model, RulesDir, locations);

  if (!target_code) {
    llvm::errs() << "ERROR: " << llvm::toString(target_code.takeError())
                 << '\n';
    return EXIT_FAILURE;
  }
  if (!preserve_c && target_code->empty()) {
    llvm::errs() << "ERROR: empty output file\n";
    return EXIT_FAILURE;
  }

  return WriteOutput(OutputFile.getValue(), std::move(*target_code),
                     Pretty && !preserve_c, source_lines)
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}
