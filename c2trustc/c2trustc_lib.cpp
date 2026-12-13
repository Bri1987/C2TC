// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "c2trustc_lib.h"

#include <llvm/Config/llvm-config.h>

#if LLVM_VERSION_MAJOR == 15
#include <clang/Driver/Options.h>
#else
#include <clang/Options/Options.h>
#endif
#include <clang/Tooling/ArgumentsAdjusters.h>
#include <clang/Tooling/CompilationDatabase.h>
#include <clang/Tooling/Syntax/Tokens.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Option/ArgList.h>
#include <llvm/Option/OptTable.h>
#include <llvm/Support/MemoryBuffer.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <set>

#include "ast_consumer.h"
#include "compat/platform_flags.h"
#include "converter2/combine.h"
#include "converter2/converter.h"
#include "converter2/rules/registry.h"
#include "converter2/rules/rules_loader.h"
#include "converter2/source.h"
#include "converter2/support.h"
#include "converter2/trustc_files.h"
#include "frontend_action.h"

namespace cpp2rust {
std::filesystem::path DefaultRulesDirectory() { return RULES_IR_DIR; }

namespace {
std::filesystem::path TargetRulesDirectory(const std::string &rules_dir) {
  return rules_dir.empty() ? DefaultRulesDirectory()
                           : std::filesystem::path(rules_dir);
}

namespace c2 = converter2;
using TokenCollector = clang::syntax::TokenCollector;
#if LLVM_VERSION_MAJOR == 15
using clang::driver::getDriverOptTable;
namespace driver_options = clang::driver::options;
#else
using clang::getDriverOptTable;
namespace driver_options = clang::options;
#endif

c2::TokenDigest TokenDigest(const clang::syntax::TokenBuffer &tokens) {
  return c2::ExpandedTokenDigest(tokens, c2::RulesLoader::kRuleBufferName);
}

void ReplayFeatureTestMacros(clang::CompilerInstance &ci,
                             const FrontendAction::Inputs &inputs,
                             std::vector<std::string> &args,
                             bool replay_command_line = false) {
  const auto &sm = ci.getSourceManager();
  clang::SourceLocation first_include;
  for (const auto &input : inputs)
    for (const auto &include : input.system_includes)
      if (first_include.isInvalid() ||
          sm.isBeforeInTranslationUnit(include.hash, first_include))
        first_include = include.hash;
  if (first_include.isInvalid())
    return;

  auto &pp = ci.getPreprocessor();
  // Normalization expands the program but rereads the system include lines.
  // Restore the feature settings that were active before those headers.
  for (auto name :
       {"_GNU_SOURCE", "_POSIX_C_SOURCE", "_XOPEN_SOURCE",
        "_XOPEN_SOURCE_EXTENDED", "_DEFAULT_SOURCE", "_LARGEFILE_SOURCE",
        "_LARGEFILE64_SOURCE", "_FILE_OFFSET_BITS", "_TIME_BITS",
        "__STDC_WANT_IEC_60559_TYPES_EXT__"}) {
    const auto active =
        pp.getMacroDefinitionAtLoc(pp.getIdentifierInfo(name), first_include);
    const auto *macro = active.getMacroInfo();
    if (!macro || macro->isFunctionLike())
      continue;
    auto location = macro->getDefinitionLoc();
    const auto decomposed = sm.getDecomposedLoc(location);
    const bool source_defined =
        std::ranges::any_of(inputs, [&](const auto &input) {
          return input.file == decomposed.first &&
                 decomposed.second < input.original.size();
        });
    if (!source_defined &&
        !(replay_command_line && sm.isWrittenInCommandLineFile(location)))
      continue;

    std::string definition = std::string("-D") + name + '=';
    for (const auto &token : macro->tokens()) {
      if (token.hasLeadingSpace())
        definition += ' ';
      definition += pp.getSpelling(token);
    }
    args.emplace_back(std::string("-U") + name);
    args.push_back(std::move(definition));
  }
}

std::string ChooseSourceLineMarker(const auto &contains) {
  std::string marker = "// __c2tc_source_line";
  while (contains(marker))
    marker += '_';
  return marker + ' ';
}

using ProcessInput = std::function<llvm::Error(
    clang::CompilerInstance &, const c2::Source &,
    const FrontendAction::Inputs &, TokenCollector &)>;

FrontendActionFactory
Converter2Frontend(c2::RuleCatalog &catalog, ProcessInput process,
                   llvm::StringRef source_line_marker = {},
                   const std::vector<c2::SourceLine> *origins = nullptr) {
  return FrontendActionFactory(
      [&catalog, process = std::move(process), source_line_marker, origins](
          clang::CompilerInstance &ci, const FrontendAction::Inputs &inputs) {
        ci.getPreprocessor().AddPragmaHandler(
            new c2::RulesLoader::PragmaHandler(ci, catalog));
        auto collector = std::make_shared<TokenCollector>(ci.getPreprocessor());
        return std::make_unique<ASTConsumer>([&ci, &inputs, process, collector,
                                              source_line_marker,
                                              origins](clang::ASTContext &) {
          auto &diagnostics = ci.getDiagnostics();
          if (diagnostics.hasErrorOccurred())
            return;
          auto convert = [&]() -> llvm::Error {
            if (ci.getLangOpts().CPlusPlus)
              return llvm::createStringError(
                  llvm::inconvertibleErrorCode(),
                  "[C2TC-UNSUPPORTED] Input must be C source.");
            c2::Source source(ci.getSourceManager(), ci.getLangOpts(),
                              source_line_marker, origins);
            for (const auto &input : inputs) {
              if (input.pragma_operator.isValid())
                return llvm::createStringError(
                    llvm::inconvertibleErrorCode(),
                    "%s: [C2TC-UNSUPPORTED] pragma operator cannot be "
                    "normalized",
                    input.pragma_operator.printToString(ci.getSourceManager())
                        .c_str());
              if (auto error = source.AddFile(
                      input.file, input.original, input.first_macro,
                      input.system_includes, input.active_pragmas,
                      input.skipped_includes))
                return error;
            }
            return process(ci, source, inputs, *collector);
          };
          if (auto error = convert())
            diagnostics.Report(diagnostics.getCustomDiagID(
                clang::DiagnosticsEngine::Error, "%0"))
                << llvm::toString(std::move(error));
        });
      },
      c2::RulesLoader::kPragmaName);
}

llvm::Error EmitConverter2(clang::CompilerInstance &ci,
                           const c2::Source &source, c2::RuleCatalog &catalog,
                           std::string &output) {
  c2::RuleRegistry rules(ci.getSema(), catalog);
  c2::SymbolTable symbols;
  c2::Names names(ci.getASTContext(), symbols);
  auto text = c2::ConvertUnit(rules, source,
                              ci.getSourceManager().getMainFileID(), names);
  if (!text)
    return text.takeError();
  output = std::move(*text);
  return llvm::Error::success();
}

void ConfigureDirectoryTool(clang::tooling::ClangTool &tool,
                            bool replay = false) {
  tool.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
      getPlatformClangBeginFlags(),
      clang::tooling::ArgumentInsertPosition::BEGIN));
  tool.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
      getPlatformClangEndFlags(), clang::tooling::ArgumentInsertPosition::END));
  // A static inline function expanded from a header can become unused in the
  // composed source. The original parse still enforces its warning options.
  if (replay)
    tool.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
        "-Wno-error=unused-function",
        clang::tooling::ArgumentInsertPosition::END));
}

std::string AbsoluteInput(const clang::tooling::CompileCommand &command) {
  return std::filesystem::absolute(std::filesystem::path(command.Directory) /
                                   command.Filename)
      .lexically_normal()
      .string();
}

llvm::Expected<std::string>
ReadOriginalC(const clang::tooling::CompilationDatabase &database) {
  const auto commands = database.getAllCompileCommands();
  if (commands.size() != 1)
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "converter2 unsafe can copy one C source to --o; build multi-file C "
        "inputs with their original compilation database");
  auto path = AbsoluteInput(commands.front());
  if (!path.ends_with(".c"))
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "[C2TC-UNSUPPORTED] Input must be C source.");
  auto source = llvm::MemoryBuffer::getFile(path);
  if (!source)
    return llvm::errorCodeToError(source.getError());
  return (*source)->getBuffer().str();
}

clang::tooling::CommandLineArguments
WithoutMacroOptions(const clang::tooling::CommandLineArguments &args,
                    llvm::StringRef) {
  clang::tooling::CommandLineArguments result;
  for (size_t i = 0; i < args.size(); ++i) {
    const auto &arg = args[i];
    if (arg == "-D" || arg == "-U")
      ++i;
    else if (!arg.starts_with("-D") && !arg.starts_with("-U"))
      result.push_back(arg);
  }
  return result;
}

clang::tooling::CommandLineArguments
CompositionDriverOptions(const clang::tooling::CommandLineArguments &args,
                         bool strip_pic,
                         std::vector<std::string> *removed_pic = nullptr) {
  if (args.empty())
    return args;
  std::vector<const char *> argv;
  for (const auto &arg : llvm::drop_begin(args))
    argv.push_back(arg.c_str());
  unsigned missing_index, missing_count;
  const auto parsed =
      getDriverOptTable().ParseArgs(argv, missing_index, missing_count);
  using namespace driver_options;
  std::vector<bool> removed(args.size());
  if (strip_pic) {
    for (const auto *arg :
         parsed.filtered(OPT_fpic, OPT_fPIC, OPT_fpie, OPT_fPIE, OPT_fno_pic,
                         OPT_fno_PIC, OPT_fno_pie, OPT_fno_PIE)) {
      const auto index = arg->getIndex() + 1;
      removed[index] = true;
      if (removed_pic)
        removed_pic->push_back(args[index]);
    }
  }
  // The original TU is parsed with its full diagnostics. These warning
  // presets can differ across targets without changing how C is parsed.
  for (const auto *arg : parsed.filtered(OPT_W_Group)) {
    const auto index = arg->getIndex() + 1;
    if (args[index] == "-Wall" || args[index] == "-Wextra" ||
        args[index] == "-Wpedantic")
      removed[index] = true;
  }
  clang::tooling::CommandLineArguments result;
  for (const auto &arg : llvm::enumerate(args))
    if (!removed[arg.index()])
      result.push_back(arg.value());
  return result;
}

std::vector<std::string>
ComparableOptions(const clang::tooling::CompileCommand &command,
                  const std::string &absolute) {
  auto args = clang::tooling::getClangStripDependencyFileAdjuster()(
      command.CommandLine, command.Filename);
  args = clang::tooling::getClangStripOutputAdjuster()(args, command.Filename);
  const auto directory = std::filesystem::absolute(command.Directory);
  std::vector<bool> source_arguments(args.size());
  if (!args.empty()) {
    std::vector<const char *> argv;
    for (const auto &arg : llvm::drop_begin(args))
      argv.push_back(arg.c_str());
    unsigned missing_index, missing_count;
    const auto parsed =
        getDriverOptTable().ParseArgs(argv, missing_index, missing_count);
    for (const auto *input : parsed.filtered(driver_options::OPT_INPUT))
      if ((directory / input->getValue()).lexically_normal() == absolute)
        source_arguments[input->getIndex() + 1] = true;
  }
  std::vector<std::string> options;
  for (const auto &arg : llvm::enumerate(args))
    if (!source_arguments[arg.index()] && arg.value() != "-c")
      options.push_back(arg.value());
  // The combined parse can use any TU's working directory when its include
  // search paths resolve to the same locations.
  for (size_t i = 0; i < options.size(); ++i) {
    auto arg = llvm::StringRef(options[i]);
    if (arg == "-I" || arg == "-isystem" || arg == "-iquote" ||
        arg == "-idirafter" || arg == "-include" || arg == "-imacros" ||
        arg == "-isysroot") {
      if (++i != options.size())
        options[i] = (directory / options[i]).lexically_normal().string();
    } else if (arg != "-I-" && arg.consume_front("-I") && !arg.empty()) {
      options[i] = "-I" + (directory / arg.str()).lexically_normal().string();
    }
  }
  return options;
}

clang::tooling::CommandLineArguments
WithoutUserIncludeOptions(const clang::tooling::CommandLineArguments &args,
                          std::vector<std::string> *paths = nullptr) {
  clang::tooling::CommandLineArguments result;
  for (size_t i = 0; i < args.size(); ++i) {
    llvm::StringRef arg = args[i];
    if (arg == "-I" && i + 1 < args.size()) {
      arg = args[++i];
    } else if (arg == "-I-" || !std::string_view(arg).starts_with("-I") ||
               arg == "-I") {
      result.push_back(arg.str());
      continue;
    } else {
      arg = arg.drop_front(2);
    }
    if (paths)
      paths->push_back(arg.str());
  }
  return result;
}

using EmitCombined = std::function<llvm::Error(
    clang::CompilerInstance &, const c2::Source &, c2::RuleCatalog &,
    c2::SharedHeaderUses *, bool)>;
using VirtualFiles = std::map<std::string, std::string>;

struct BatchInputs {
  const VirtualFiles &virtual_files;
  clang::DiagnosticConsumer &diagnostics;
  std::string &invalid_input;
};
llvm::Error
TranspileCombined(const clang::tooling::CompilationDatabase &database,
                  const std::filesystem::path &rules_dir,
                  c2::TrustCFiles *layout, EmitCombined generate,
                  SourceLineFiles *source_lines,
                  const BatchInputs *batch = nullptr) {
  const auto commands = database.getAllCompileCommands();
  if (commands.empty())
    return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                   "compilation database has no inputs");
  std::vector<std::string> files;
  std::vector<std::string> first_includes, shared_includes;
  const auto options = WithoutUserIncludeOptions(
      ComparableOptions(commands.front(), AbsoluteInput(commands.front())),
      &first_includes);
  std::vector<std::string> first_pic;
  const auto first_options =
      CompositionDriverOptions(options, true, &first_pic);
  const auto shared = WithoutMacroOptions(first_options, {});
  bool different_macros = false;
  bool different_includes = false;
  bool different_pic = false;
  for (const auto &command : commands) {
    auto file = AbsoluteInput(command);
    std::vector<std::string> includes;
    const auto unit_options =
        WithoutUserIncludeOptions(ComparableOptions(command, file), &includes);
    std::vector<std::string> pic;
    const auto comparable = CompositionDriverOptions(unit_options, true, &pic);
    if (!file.ends_with(".c") || WithoutMacroOptions(comparable, {}) != shared)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "combined conversion requires C files with common language, target "
          "and system include options");
    different_macros |= comparable != first_options;
    different_includes |= includes != first_includes;
    different_pic |= pic != first_pic;
    for (const auto &path : includes)
      if (!llvm::is_contained(shared_includes, path))
        shared_includes.push_back(path);
    files.push_back(std::move(file));
  }
  auto use_shared_includes =
      [&](const clang::tooling::CommandLineArguments &args, llvm::StringRef) {
        auto result = WithoutUserIncludeOptions(args);
        for (const auto &path : shared_includes)
          result.push_back("-I" + path);
        return result;
      };
  // A library and its executable can have different PIC flags. Replay both
  // without the per-unit flags and require that retained tokens still agree.
  auto use_shared_driver_options =
      [different_pic](const clang::tooling::CommandLineArguments &args,
                      llvm::StringRef) {
        return CompositionDriverOptions(args, different_pic);
      };
  std::ranges::sort(files);
  if (std::adjacent_find(files.begin(), files.end()) != files.end())
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "combined conversion needs one command per file");
  struct Input {
    c2::UnitInterface interface;
    std::string normalized;
    c2::TokenDigest tokens;
    std::vector<std::string> feature_args;
    std::vector<c2::IncludeBoundary> includes;
    std::vector<c2::DeclarationSpan> declarations;
    std::vector<c2::SourceLine> lines;
  };
  std::vector<Input> captured(files.size());
  std::vector<unsigned> entries;
  std::map<std::string, std::string> snapshots;
  c2::RuleCatalog catalog({}, rules_dir);
  auto input_path = [](const clang::CompilerInstance &ci,
                       clang::FileEntryRef entry) {
    llvm::SmallString<256> path(entry.getName());
    ci.getFileManager().makeAbsolutePath(path);
    return std::filesystem::path(path.str().str()).lexically_normal().string();
  };
  auto index = [&](const clang::CompilerInstance &ci, clang::FileID main) {
    auto entry = ci.getSourceManager().getFileEntryRefForID(main);
    auto path = entry ? input_path(ci, *entry) : std::string();
    return std::ranges::find(files, path) - files.begin();
  };
  auto read = Converter2Frontend(
      catalog,
      [&](clang::CompilerInstance &ci, const c2::Source &source,
          const FrontendAction::Inputs &inputs,
          TokenCollector &collector) -> llvm::Error {
        auto &sm = ci.getSourceManager();
        auto main = sm.getMainFileID();
        auto unit = index(ci, main);
        if (unit == std::ssize(files))
          return llvm::createStringError(
              llvm::inconvertibleErrorCode(),
              "cannot identify input in compilation database");
        for (const auto &input : inputs) {
          if (auto entry = sm.getFileEntryRefForID(input.file)) {
            auto [snapshot, fresh] = snapshots.try_emplace(
                input_path(ci, *entry), input.original.str());
            if (!fresh && snapshot->second != input.original)
              return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                             "source changed while collecting "
                                             "inputs: %s (%zu and %zu bytes)",
                                             snapshot->first.c_str(),
                                             snapshot->second.size(),
                                             input.original.size());
          }
        }
        auto tokens = std::move(collector).consume();
        auto &input = captured[unit];
        auto text = source.NormalizePreprocessor(
            main, tokens, layout ? &input.includes : nullptr,
            source_lines ? &input.lines : nullptr);
        if (!text)
          return text.takeError();
        input.normalized = std::move(*text);
        input.tokens = TokenDigest(tokens);
        ReplayFeatureTestMacros(ci, inputs, input.feature_args,
                                different_macros);
        auto &interface = input.interface;
        interface = c2::DescribeUnit(ci.getASTContext(), main);
        // A directory can contain an application and separate test executables.
        // Only per-file output can preserve those independent entry points.
        if (layout && interface.defines_main) {
          entries.push_back(unit);
          interface.symbols.erase("main");
        }
        return llvm::Error::success();
      });
  auto configure = [&](clang::tooling::ClangTool &tool, bool replay = false) {
    ConfigureDirectoryTool(tool, replay);
    if (batch) {
      tool.setDiagnosticConsumer(&batch->diagnostics);
      tool.setPrintErrorMessage(false);
      tool.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
          "-fno-caret-diagnostics",
          clang::tooling::ArgumentInsertPosition::END));
    }
  };
  // The main file is remapped to append the rules pragma. A fresh file
  // manager keeps that remap out of other units that include the same path.
  for (const auto &file : files) {
    clang::tooling::ClangTool collect(database, {file});
    configure(collect);
    if (batch) {
      auto input = batch->virtual_files.find(file);
      if (input != batch->virtual_files.end())
        collect.mapVirtualFile(file, input->second);
    }
    if (collect.run(&read)) {
      if (batch)
        batch->invalid_input = file;
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "failed to collect C translation units");
    }
  }
  for (const auto &[path, snapshot] : snapshots) {
    if (batch && batch->virtual_files.contains(path))
      continue;
    auto current = llvm::MemoryBuffer::getFile(path);
    if (!current || (*current)->getBuffer() != snapshot)
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "source changed between parses: %s",
                                     path.c_str());
  }
  // Each real unit is a separate program if they all define main.
  // Probes added by --all-files contribute headers, never a linked object.
  const auto probes = batch ? std::ranges::count_if(files, [&](const auto &file) {
    return batch->virtual_files.contains(file);
  }) : 0;
  const bool independent =
      entries.size() > 1 && entries.size() + probes == files.size();
  std::vector<c2::UnitComposition> compositions;
  if (!independent)
    compositions.emplace_back(files);
  for (unsigned i = 0; i < captured.size(); ++i) {
    if (independent)
      compositions.emplace_back(std::vector<std::string>{files[i]});
    if (auto error = compositions.back().Add(independent ? 0 : i,
                                             captured[i].interface))
      return error;
    captured[i].interface = {};
  }
  for (auto &composition : compositions)
    composition.PrepareNames();
  std::vector<std::string> fragments(files.size());
  auto rewrite = Converter2Frontend(
      catalog,
      [&](clang::CompilerInstance &ci, const c2::Source &source,
          const FrontendAction::Inputs &inputs,
          TokenCollector &collector) -> llvm::Error {
        auto main = ci.getSourceManager().getMainFileID();
        auto unit = index(ci, main);
        if (unit == std::ssize(files))
          return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                         "[C2TC-INTERNAL] cannot identify the "
                                         "translation unit being composed");
        // Every normalized unit must replay under the same search paths as
        // the final parse. A shared path can otherwise shadow a retained
        // header.
        if (inputs.size() != 1 || TokenDigest(std::move(collector).consume()) !=
                                      captured[unit].tokens)
          return llvm::createStringError(
              llvm::inconvertibleErrorCode(),
              different_includes
                  ? "[C2TC-UNSUPPORTED] shared -I paths change header lookup "
                    "or "
                    "preprocessed tokens in %s"
                  : "preprocessed tokens changed while composing %s",
              files[unit].c_str());
        if (auto error = source.CheckPlainInput(main))
          return error;
        auto text =
            c2::ComposeUnit(ci.getASTContext(), main, source,
                            compositions[independent ? unit : 0],
                            independent ? 0 : unit,
                            layout ? &captured[unit].includes : nullptr,
                            layout ? &captured[unit].declarations : nullptr,
                            source_lines ? &captured[unit].lines : nullptr);
        if (!text)
          return text.takeError();
        fragments[unit] = std::move(*text);
        return llvm::Error::success();
      });
  for (size_t i = 0; i < files.size(); ++i) {
    clang::tooling::ClangTool compose(database, {files[i]});
    compose.appendArgumentsAdjuster(use_shared_driver_options);
    if (different_macros)
      compose.appendArgumentsAdjuster(WithoutMacroOptions);
    if (different_includes)
      compose.appendArgumentsAdjuster(use_shared_includes);
    compose.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
        captured[i].feature_args, clang::tooling::ArgumentInsertPosition::END));
    configure(compose, true);
    compose.mapVirtualFile(files[i], captured[i].normalized);
    if (compose.run(&rewrite))
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "failed to compose C translation units");
  }
  std::string combined;
  std::vector<c2::SourceLine> combined_lines;
  if (layout)
    for (const auto &input : captured)
      layout->CountIncludes(input.includes);
  for (unsigned i = 0; i < files.size(); ++i) {
    auto &lines = captured[i].lines;
    for (auto &line : lines)
      line.file = i;
    if (layout) {
      if (auto error = layout->Add(files[i], fragments[i], captured[i].includes,
                                   captured[i].declarations, lines))
        return error;
    } else {
      for (auto line : lines) {
        line.offset += combined.size();
        combined_lines.push_back(line);
      }
      combined += fragments[i] + "\n\n";
    }
  }
  if (source_lines) {
    source_lines->paths = files;
    source_lines->marker = ChooseSourceLineMarker([&](llvm::StringRef marker) {
      return std::ranges::any_of(snapshots, [&](const auto &snapshot) {
        return llvm::StringRef(snapshot.second).contains(marker);
      });
    });
  }
  if (entries.empty())
    entries.push_back(0);
  std::ranges::sort(entries);
  const bool shared_entries =
      entries.size() > 1 &&
      (!independent || std::ranges::any_of(captured, [](const Input &input) {
         return !input.includes.empty();
       }));
  c2::SharedHeaderUses shared_headers;
  auto convert_entry = [&](unsigned entry, bool collect) -> llvm::Error {
    if (layout) {
      if (auto error = layout->Compose(entries, entry))
        return error;
      if (batch)
        for (const auto &[path, _] : batch->virtual_files)
          layout->MarkProbe(path);
    }
    clang::tooling::ClangTool emit(database, {files[entry]});
    emit.appendArgumentsAdjuster(use_shared_driver_options);
    if (different_macros)
      emit.appendArgumentsAdjuster(WithoutMacroOptions);
    if (different_includes)
      emit.appendArgumentsAdjuster(use_shared_includes);
    // The final parse also rereads system headers. Preserve the feature
    // settings when all units agree, without imposing one unit's macros on
    // other translation units.
    const auto &features = captured.front().feature_args;
    if (std::ranges::all_of(captured, [&](const Input &input) {
          return input.feature_args == features;
        }))
      emit.appendArgumentsAdjuster(clang::tooling::getInsertArgumentAdjuster(
          features, clang::tooling::ArgumentInsertPosition::END));
    configure(emit, true);
    emit.mapVirtualFile(files[entry], layout ? layout->source() : combined);
    auto finish = Converter2Frontend(
        catalog,
        [&](clang::CompilerInstance &ci, const c2::Source &source,
            const FrontendAction::Inputs &,
            TokenCollector &) {
          return generate(ci, source, catalog,
                          shared_entries ? &shared_headers : nullptr,
                          collect);
        },
        source_lines ? llvm::StringRef(source_lines->marker) : llvm::StringRef(),
        layout ? &layout->lines() : &combined_lines);
    if (emit.run(&finish))
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "failed to convert combined C source");
    return llvm::Error::success();
  };
  // Analyze independent programs first, then emit shared headers with the
  // union of required support. Ordinary single-target builds need one pass.
  if (shared_entries)
    for (unsigned entry : entries)
      if (auto error = convert_entry(entry, true))
        return error;
  for (unsigned entry : entries)
    if (auto error = convert_entry(entry, false))
      return error;
  return llvm::Error::success();
}

} // namespace

std::string TranspileSrc(std::string_view cc_code, Model model,
                         const std::vector<std::string_view> &cxx_flags,
                         const std::string &rules_dir,
                         std::string_view filename,
                         SourceLineFiles *source_lines) {
  const bool is_header = filename.ends_with(".h");
  const bool is_c_input = filename.ends_with(".c") || is_header;
  if (model == Model::kUnsafe)
    return is_c_input ? std::string(cc_code) : std::string();

  auto tool_args = getPlatformClangBeginFlags();
  tool_args.push_back("-fparse-all-comments");
  tool_args.insert(tool_args.end(), cxx_flags.begin(), cxx_flags.end());
  if (is_header)
    tool_args.push_back("-xc-header");
  auto end_flags = getPlatformClangEndFlags();
  tool_args.insert(tool_args.end(), end_flags.begin(), end_flags.end());

  std::string rs_code;
  auto input_name = std::filesystem::absolute(filename).string();
  if (source_lines) {
    source_lines->paths = {input_name};
    source_lines->marker = ChooseSourceLineMarker([&](llvm::StringRef marker) {
      return llvm::StringRef(cc_code).contains(marker);
    });
  }
  auto run = [&](FrontendActionFactory &factory, std::string_view source) {
    return clang::tooling::runToolOnCodeWithArgs(
        factory.create(), source, tool_args, input_name,
        is_c_input ? CLANG_C_COMPILER : CLANG_CXX_COMPILER);
  };
  c2::RuleCatalog catalog({}, TargetRulesDirectory(rules_dir));
  std::optional<std::string> normalized;
  std::vector<c2::SourceLine> normalized_lines;
  std::optional<c2::TokenDigest> expected_tokens;
  auto process = [&](clang::CompilerInstance &ci, const c2::Source &source,
                     const FrontendAction::Inputs &inputs,
                     TokenCollector &collector) -> llvm::Error {
    auto main = ci.getSourceManager().getMainFileID();
    auto error = source.CheckPlainInput(main);
    if (error || inputs.size() != 1) {
      if (expected_tokens) {
        if (error)
          return error;
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "preprocessor normalization left an external user input");
      }
      llvm::consumeError(std::move(error));
      auto tokens = std::move(collector).consume();
      auto text = source.NormalizePreprocessor(
          main, tokens, nullptr, source_lines ? &normalized_lines : nullptr);
      if (!text)
        return text.takeError();
      expected_tokens = TokenDigest(tokens);
      normalized = std::move(*text);
      ReplayFeatureTestMacros(ci, inputs, tool_args);
      return llvm::Error::success();
    }
    if (expected_tokens &&
        TokenDigest(std::move(collector).consume()) != *expected_tokens)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "preprocessed tokens changed on the second parse");
    return EmitConverter2(ci, source, catalog, rs_code);
  };
  auto first = Converter2Frontend(
      catalog, process,
      source_lines ? llvm::StringRef(source_lines->marker) : llvm::StringRef());
  if (!run(first, cc_code))
    return {};
  if (normalized) {
    auto second =
        Converter2Frontend(catalog, process,
                           source_lines ? llvm::StringRef(source_lines->marker)
                                        : llvm::StringRef(),
                           &normalized_lines);
    if (!run(second, *normalized))
      return {};
  }
  if (is_header)
    rs_code.insert(0, "#pragma once\n");
  return rs_code;
}

static llvm::Expected<std::unique_ptr<clang::tooling::CompilationDatabase>>
LoadDatabase(std::string_view build_dir) {
  std::string error;
  auto db =
      clang::tooling::CompilationDatabase::loadFromDirectory(build_dir, error);
  if (!db)
    return llvm::createStringError(llvm::inconvertibleErrorCode(), "%s",
                                   error.c_str());
  return db;
}

llvm::Expected<std::string> TranspileDir(std::string_view build_dir,
                                         Model model,
                                         const std::string &rules_dir,
                                         SourceLineFiles *source_lines) {
  auto db = LoadDatabase(build_dir);
  if (!db)
    return db.takeError();
  if (model == Model::kUnsafe)
    return ReadOriginalC(**db);
  std::string output;
  auto emit = [&](auto &ci, auto &source, auto &catalog, auto *, bool) {
    return EmitConverter2(ci, source, catalog, output);
  };
  if (auto error = TranspileCombined(**db, TargetRulesDirectory(rules_dir),
                                     nullptr, emit, source_lines))
    return std::move(error);
  return output;
}

namespace {
llvm::Expected<TrustCOutputs>
EmitFiles(const clang::tooling::CompilationDatabase &database,
          const std::string &rules_dir, c2::TrustCFiles &layout,
          SourceLineFiles *source_lines, const BatchInputs *batch = nullptr) {
  TrustCOutputs output;
  auto emit = [&](auto &ci, auto &source, auto &catalog,
                  c2::SharedHeaderUses *shared, bool collect) -> llvm::Error {
    c2::RuleRegistry rules(ci.getSema(), catalog);
    c2::SymbolTable symbols;
    c2::Names names(ci.getASTContext(), symbols);
    auto result = c2::ConvertFiles(
        rules, source, ci.getSourceManager().getMainFileID(), names, layout,
        shared, collect);
    if (!result)
      return result.takeError();
    // Header probes are not linked. Their private definitions may differ
    // between entry points, unlike the headers they pull into the project.
    if (batch)
      std::erase_if(*result, [&](const auto &file) {
        return layout.IsProbe(file.first);
      });
    // Never pick a target-dependent spelling for a shared file.
    output.merge(*result);
    for (const auto &[file, text] : *result)
      if (output.at(file) != text)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "different TrustC output for shared file across entry points: %s",
            file.string().c_str());
    return llvm::Error::success();
  };
  if (auto error = TranspileCombined(database, TargetRulesDirectory(rules_dir),
                                     &layout, emit, source_lines, batch))
    return std::move(error);
  return output;
}
} // namespace

llvm::Expected<TrustCOutputs>
TranspileFiles(std::string_view build_dir, const std::string &rules_dir,
               SourceLineFiles *source_lines) {
  auto db = LoadDatabase(build_dir);
  if (!db)
    return db.takeError();
  c2::TrustCFiles layout;
  return EmitFiles(**db, rules_dir, layout, source_lines);
}

namespace {
namespace fs = std::filesystem;
using clang::tooling::CompileCommand;

class ProjectCommands : public clang::tooling::CompilationDatabase {
public:
  void add(CompileCommand command) {
    auto file = AbsoluteInput(command);
    commands_.emplace(std::move(file), std::move(command));
  }

  std::vector<CompileCommand>
  getCompileCommands(llvm::StringRef file) const override {
    auto command =
        commands_.find(std::string_view(file.data(), file.size()));
    if (command == commands_.end())
      return {};
    return {command->second};
  }

  std::vector<CompileCommand> getAllCompileCommands() const override {
    std::vector<CompileCommand> commands;
    commands.reserve(commands_.size());
    for (const auto &[file, command] : commands_)
      commands.push_back(command);
    return commands;
  }

private:
  std::map<std::string, CompileCommand, std::less<>> commands_;
};

class FirstError : public clang::DiagnosticConsumer {
public:
  void HandleDiagnostic(clang::DiagnosticsEngine::Level level,
                        const clang::Diagnostic &diagnostic) override {
    DiagnosticConsumer::HandleDiagnostic(level, diagnostic);
    if (level < clang::DiagnosticsEngine::Error || !message.empty())
      return;
    llvm::SmallString<160> text;
    diagnostic.FormatDiagnostic(text);
    if (diagnostic.getLocation().isValid() && diagnostic.hasSourceManager())
      message =
          diagnostic.getLocation().printToString(diagnostic.getSourceManager()) +
          ": ";
    message += text.str();
  }

  std::string message;
};

fs::path AbsoluteDirectory(const fs::path &path) {
  auto directory = fs::absolute(path).lexically_normal();
  if (!directory.has_filename() && directory.has_relative_path())
    directory = directory.parent_path();
  return directory;
}

llvm::Expected<std::set<fs::path>> ScanSourceTree(const fs::path &root,
                                                 const fs::path &build,
                                                 const fs::path &output) {
  std::set<fs::path> files;
  std::error_code error;
  fs::recursive_directory_iterator current(root, error), end;
  while (!error && current != end) {
    const auto &entry = *current;
    const auto &path = entry.path();
    if (path == build || path == output || path.filename() == ".git") {
      current.disable_recursion_pending();
    } else if ((path.extension() == ".c" || path.extension() == ".h") &&
               entry.is_regular_file(error)) {
      files.insert(path);
    }
    if (!error)
      current.increment(error);
  }
  if (error)
    return llvm::createStringError(error, "cannot scan %s: %s",
                                   root.string().c_str(),
                                   error.message().c_str());
  return files;
}

fs::path OutputFor(const fs::path &root, const fs::path &file) {
  auto relative = file.lexically_relative(root);
  return relative.replace_extension(file.extension() == ".c" ? ".tc" : ".th");
}

struct ProjectInput {
  fs::path file;
  CompileCommand command;
};
} // namespace

llvm::Expected<ProjectTranslation>
TranspileAllFiles(std::string_view build_dir, const fs::path &source_root,
                  const fs::path &output_dir, const std::string &rules_dir,
                  SourceLineFiles *source_lines) {
  auto db = LoadDatabase(build_dir);
  if (!db)
    return db.takeError();
  const auto root = AbsoluteDirectory(source_root);
  auto files = ScanSourceTree(root, AbsoluteDirectory(build_dir),
                              AbsoluteDirectory(output_dir));
  if (!files)
    return files.takeError();

  std::map<fs::path, std::vector<CompileCommand>> commands;
  for (auto &command : (*db)->getAllCompileCommands()) {
    fs::path file(AbsoluteInput(command));
    if (file.extension() == ".c") {
      files->insert(file);
      commands[file].push_back(std::move(command));
    }
  }
  if (files->empty())
    return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                   "source tree has no C sources or headers");

  ProjectTranslation result;
  std::map<fs::path, std::string> reasons;
  std::vector<ProjectInput> sources;
  for (const auto &[file, entries] : commands) {
    if (entries.size() == 1)
      sources.push_back({file, entries.front()});
    else
      reasons.emplace(file, "multiple compile commands; select one target");
  }

  VirtualFiles virtual_files;
  ProjectCommands accepted;
  auto output_root = root;
  auto has_output = [&](const fs::path &path) {
    return result.outputs.contains(OutputFor(output_root, path));
  };
  auto convert = [&](const ProjectCommands &inputs,
                     std::string &invalid_input) -> std::string {
    c2::TrustCFiles layout(root);
    SourceLineFiles locations;
    FirstError diagnostic;
    BatchInputs batch{virtual_files, diagnostic, invalid_input};
    auto outputs = EmitFiles(inputs, rules_dir, layout,
                             source_lines ? &locations : nullptr, &batch);
    if (!outputs) {
      auto error = llvm::toString(outputs.takeError());
      return diagnostic.message.empty() ? std::move(error)
                                        : std::move(diagnostic.message);
    }
    output_root = layout.root();
    result.outputs = std::move(*outputs);
    if (source_lines)
      *source_lines = std::move(locations);
    return {};
  };

  // Keep accepted inputs together so every emitted file shares the same
  // symbol and header mapping, even after retrying a failed batch.
  std::set<fs::path> invalid_files;
  auto keep_convertible = [&](auto &&retry, std::vector<ProjectInput> batch)
      -> void {
    while (!batch.empty()) {
      auto trial = accepted;
      for (const auto &entry : batch)
        trial.add(entry.command);
      std::string invalid_input;
      auto error = convert(trial, invalid_input);
      if (error.empty()) {
        accepted = std::move(trial);
        return;
      }
      // An input rejected in its original compile context cannot be fixed by
      // splitting the target. Drop it while keeping its peers together.
      auto invalid = std::ranges::find_if(batch, [&](const auto &entry) {
        return !invalid_input.empty() &&
               AbsoluteInput(entry.command) == invalid_input;
      });
      if (invalid != batch.end()) {
        reasons[invalid->file] = std::move(error);
        invalid_files.insert(invalid->file);
        batch.erase(invalid);
        continue;
      }
      if (batch.size() == 1) {
        reasons[batch.front().file] = std::move(error);
      } else {
        auto middle = batch.begin() + batch.size() / 2;
        retry(retry, {batch.begin(), middle});
        retry(retry, {middle, batch.end()});
      }
      return;
    }
  };
  auto add_available = [&](std::vector<ProjectInput> pending) {
    while (!pending.empty()) {
      const auto previous = result.outputs.size();
      keep_convertible(keep_convertible, pending);
      if (result.outputs.size() == previous)
        break;
      std::erase_if(pending, [&](const auto &entry) {
        return has_output(entry.file) || invalid_files.contains(entry.file);
      });
    }
  };
  add_available(sources);

  if (!sources.empty()) {
    auto translated = std::ranges::find_if(
        sources, [&](const auto &entry) { return has_output(entry.file); });
    const auto &profile =
        translated == sources.end() ? sources.front() : *translated;
    auto header_flags =
        ComparableOptions(profile.command, profile.file.string());
    header_flags.emplace_back("-c");
    std::vector<ProjectInput> headers;
    unsigned index = 0;
    for (const auto &file : *files) {
      if (file.extension() != ".h" || has_output(file))
        continue;
      auto relative = file.lexically_relative(root).generic_string();
      if (relative.find_first_of("\"\r\n") != std::string::npos) {
        reasons.emplace(file, "path cannot be quoted in a C include");
        continue;
      }
      fs::path probe;
      do {
        probe = root / ("__c2tc_header_" + std::to_string(++index) + ".c");
      } while (fs::exists(probe) || commands.contains(probe));
      auto name = probe.string();
      virtual_files.emplace(name, "#include <stddef.h>\n#include \"" +
                                     relative + "\"\n");
      auto flags = header_flags;
      flags.push_back(name);
      headers.push_back(
          {file, CompileCommand(profile.command.Directory, name,
                                std::move(flags), "")});
    }
    add_available(std::move(headers));
  }

  for (const auto &file : *files) {
    if (has_output(file)) {
      ++result.translated;
    } else if (auto found = reasons.find(file); found != reasons.end()) {
      result.failures.emplace_back(file, std::move(found->second));
    } else {
      const char *reason = "header did not produce a TrustC file";
      if (file.extension() == ".c")
        reason = "no compile command";
      else if (sources.empty())
        reason = "no C compile command to supply header flags";
      result.failures.emplace_back(file, reason);
    }
  }
  return result;
}
} // namespace cpp2rust
