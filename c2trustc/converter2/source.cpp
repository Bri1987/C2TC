#include "converter2/source.h"

#include <clang/Lex/Lexer.h>
#include <clang/Tooling/Syntax/Tokens.h>
#include <clang/Tooling/Transformer/SourceCode.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/FormatVariadic.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/SHA256.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <system_error>
#include <vector>

namespace cpp2rust::converter2 {
namespace {
// 把说明文字包装成错误返回，让调用方决定怎么报告。
llvm::Error Error(const char *message) {
  return llvm::createStringError(std::errc::invalid_argument, message);
}

enum class Pragma { Other, Once, Message, Visibility, Diagnostic };

struct Directive {
  clang::SourceLocation hash;
  unsigned end;
  std::string name;
  unsigned operand = 0;
  Pragma pragma = Pragma::Other;
  std::string action;

  bool Preserve() const {
    return pragma == Pragma::Visibility || pragma == Pragma::Diagnostic;
  }
};

std::vector<Directive> Directives(clang::FileID file, llvm::StringRef text,
                                  const clang::SourceManager &sm,
                                  const clang::LangOptions &opts) {
  auto buffer = llvm::MemoryBuffer::getMemBufferCopy(text);
  clang::Lexer lexer(sm.getLocForStartOfFile(file), opts,
                     buffer->getBufferStart(), buffer->getBufferStart(),
                     buffer->getBufferEnd());
  std::vector<Directive> directives;
  clang::Token token;
  lexer.LexFromRawLexer(token);
  while (token.isNot(clang::tok::eof)) {
    if (token.isNot(clang::tok::hash) || !token.isAtStartOfLine()) {
      lexer.LexFromRawLexer(token);
      continue;
    }
    Directive directive{
        token.getLocation(), sm.getFileOffset(token.getEndLoc()), {}};
    unsigned count = 0;
    std::string pragma_namespace;
    lexer.LexFromRawLexer(token);
    while (token.isNot(clang::tok::eof) && !token.isAtStartOfLine()) {
      if (count++ == 0)
        directive.name = clang::Lexer::getSpelling(token, sm, opts);
      else if (directive.name == "include" && count == 2)
        directive.operand = sm.getFileOffset(token.getLocation());
      else if (directive.name == "pragma") {
        auto word = clang::Lexer::getSpelling(token, sm, opts);
        if (count == 2) {
          pragma_namespace = word;
          if (word == "once")
            directive.pragma = Pragma::Once;
          else if (word == "message")
            directive.pragma = Pragma::Message;
        } else if (count == 3) {
          if (pragma_namespace == "GCC" && word == "visibility")
            directive.pragma = Pragma::Visibility;
          else if ((pragma_namespace == "GCC" || pragma_namespace == "clang") &&
                   word == "diagnostic")
            directive.pragma = Pragma::Diagnostic;
        } else if (count == 4) {
          directive.action = word;
        }
      }
      directive.end = sm.getFileOffset(token.getEndLoc());
      lexer.LexFromRawLexer(token);
    }
    directives.push_back(std::move(directive));
  }
  return directives;
}

// Keep physical line breaks for diagnostics on the second parse.
std::string Blank(llvm::StringRef text) {
  std::string result(text);
  std::ranges::replace_if(
      result, [](char c) { return c != '\r' && c != '\n'; }, ' ');
  return result;
}
} // namespace

bool HasDirectSpelling(clang::SourceLocation loc,
                       const clang::SourceManager &sm,
                       const clang::LangOptions &opts) {
  if (!loc.isMacroID())
    return true;
  clang::SourceLocation begin, end;
  if (!clang::Lexer::isAtStartOfMacroExpansion(loc, sm, opts, &begin) ||
      !clang::Lexer::isAtEndOfMacroExpansion(loc, sm, opts, &end) ||
      begin != end)
    return false;
  clang::Token original, expansion;
  return !clang::Lexer::getRawToken(begin, original, sm, opts) &&
         !clang::Lexer::getRawToken(sm.getSpellingLoc(loc), expansion, sm,
                                    opts) &&
         clang::Lexer::getSpelling(original, sm, opts) ==
             clang::Lexer::getSpelling(expansion, sm, opts);
}

// 检查 original 确实是该文件开头的原文，然后记住这段文字。
llvm::Error
Source::AddFile(clang::FileID file, llvm::StringRef original,
                clang::SourceLocation first_macro,
                llvm::ArrayRef<SystemInclude> system_includes,
                llvm::ArrayRef<clang::SourceLocation> active_pragmas,
                llvm::ArrayRef<SkippedInclude> skipped_includes) {
  if (file.isInvalid() || !sm_.getSLocEntry(file).isFile())
    return Error("source snapshot requires a file buffer");
  if (sm_.getFileCharacteristic(sm_.getLocForStartOfFile(file)) !=
      clang::SrcMgr::C_User)
    return Error("system and injected rule buffers are not user input");
  auto buffer = sm_.getBufferDataOrNone(file);
  if (!buffer || !std::string_view(*buffer).starts_with(original))
    return Error("[C2TC-INTERNAL] original input does not match the parsed "
                 "buffer prefix");
  auto [it, inserted] = originals_.try_emplace(
      file, Snapshot{buffer->take_front(original.size()),
                     first_macro,
                     {system_includes.begin(), system_includes.end()},
                     {active_pragmas.begin(), active_pragmas.end()},
                     {},
                     {skipped_includes.begin(), skipped_includes.end()}});
  if (!inserted && it->second.text.size() != original.size())
    return Error("[C2TC-INTERNAL] source snapshot is already registered with a "
                 "different extent");
  if (it->second.first_macro.isInvalid())
    it->second.first_macro = first_macro;
  if (inserted && !active_pragmas.empty())
    for (const auto &directive : Directives(file, original, sm_, opts_))
      if (directive.Preserve() &&
          llvm::is_contained(active_pragmas, directive.hash)) {
        auto begin = sm_.getFileOffset(directive.hash);
        it->second.preserved_pragmas.emplace_back(begin, directive.end - begin);
      }
  return llvm::Error::success();
}

// Read 和 Apply 都先用它查出：要读或要改的文字到底在文件的哪里。
llvm::Expected<Source::LocatedRange>
Source::Locate(clang::CharSourceRange range) const {
  // 宏里展开出的数字不一定能单独改。先拒绝这类位置，防止误改宏定义或整个宏调用。
  if (auto error = clang::tooling::validateEditRange(range, sm_)) {
    if (!HasDirectSpelling(range.getBegin(), sm_, opts_) ||
        !HasDirectSpelling(range.getEnd(), sm_, opts_))
      return std::move(error);
    llvm::consumeError(std::move(error));
  }
  // AST 的末尾位置可能指向最后一个符号的开头，这里要把这个符号完整算进去。
  auto chars = clang::Lexer::makeFileCharRange(range, sm_, opts_);
  if (auto error = clang::tooling::validateEditRange(chars, sm_))
    return std::move(error);
  auto [file, begin] = sm_.getDecomposedLoc(chars.getBegin());
  auto end = sm_.getFileOffset(chars.getEnd());
  auto original = originals_.find(file);
  if (original == originals_.end())
    return Error(
        "[C2TC-INTERNAL] source file has no registered original input");
  if (end > original->second.text.size())
    return Error("source range is outside the original input");
  return LocatedRange{file, clang::tooling::Range(begin, end - begin)};
}

// 找到选中的那段原文，直接返回指向它的 StringRef，不另外复制字符串。
llvm::Expected<llvm::StringRef>
Source::Read(clang::CharSourceRange range) const {
  auto located = Locate(range);
  if (!located)
    return located.takeError();
  return originals_.find(located->file)
      ->second.text.substr(located->bytes.getOffset(),
                           located->bytes.getLength());
}

std::string Source::WithOriginalLine(clang::SourceLocation loc,
                                     std::string text) const {
  if (line_marker_.empty() || loc.isInvalid() || loc.isMacroID())
    return text;
  const auto [file, offset] = sm_.getDecomposedLoc(loc);
  if (file != sm_.getMainFileID())
    return text;
  SourceLine position{offset, 0};
  if (origins_) {
    auto original =
        std::ranges::lower_bound(*origins_, offset, {}, &SourceLine::offset);
    if (original == origins_->end() || original->offset != offset)
      return text;
    position = *original;
  } else {
    position.line = sm_.getLineNumber(file, offset);
  }
  // Keep these comments through formatting. The writer sets the final file
  // and line for the reset once the generated layout is known.
  return llvm::formatv("\n{0}{1} {2}\n{3}\n{4}end\n", line_marker_.str(),
                       position.line, position.file, text, line_marker_.str())
      .str();
}

llvm::Error Source::CheckPlainInput(clang::FileID file) const {
  auto original = originals_.find(file);
  if (original == originals_.end())
    return Error(
        "[C2TC-INTERNAL] source file has no registered original input");
  if (auto macro = original->second.first_macro; macro.isValid())
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "%s: [C2TC-UNSUPPORTED] macro expansion in the input is not supported",
        macro.printToString(sm_).c_str());
  const auto &system_includes = original->second.system_includes;
  for (const auto &directive :
       Directives(file, original->second.text, sm_, opts_))
    if (std::ranges::find(system_includes, directive.hash,
                          &SystemInclude::hash) == system_includes.end() &&
        directive.name != "undef" &&
        !(directive.Preserve() &&
          llvm::is_contained(original->second.active_pragmas, directive.hash)))
      return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                     "%s: [C2TC-UNSUPPORTED] user preprocessor "
                                     "directives are not supported",
                                     directive.hash.printToString(sm_).c_str());
  return llvm::Error::success();
}

llvm::Expected<std::string>
Source::NormalizePreprocessor(clang::FileID file,
                              const clang::syntax::TokenBuffer &tokens,
                              std::vector<IncludeBoundary> *includes,
                              std::vector<SourceLine> *lines) const {
  auto original = originals_.find(file);
  if (original == originals_.end() || &tokens.sourceManager() != &sm_)
    return Error("[C2TC-INTERNAL] preprocessor normalization requires a "
                 "registered input");
  const auto &snapshot = original->second;
  // System includes and active pragmas retain their text; user includes
  // retain their position and are replaced by the normalized header.
  struct Retained {
    unsigned begin;
    unsigned end;
    clang::FileID content;
    std::optional<clang::FileEntryRef> skipped;
  };
  const auto start = sm_.getLocForStartOfFile(file);
  std::vector<SourceEdit> edits;
  auto add = [&](unsigned begin, unsigned end, std::string text) {
    if (begin < end)
      edits.push_back(
          {clang::CharSourceRange::getCharRange(start.getLocWithOffset(begin),
                                                start.getLocWithOffset(end)),
           std::move(text)});
  };
  std::vector<Retained> retained;
  for (const auto &directive : Directives(file, snapshot.text, sm_, opts_)) {
    auto begin = sm_.getFileOffset(directive.hash);
    const auto system = std::ranges::find(snapshot.system_includes,
                                          directive.hash, &SystemInclude::hash);
    if (system != snapshot.system_includes.end()) {
      retained.push_back({begin, directive.end, {}});
      if (directive.operand && !system->operand.empty()) {
        auto spelling = system->operand;
        // A continued operand may take several diagnostic lines.
        for (char c : snapshot.text.slice(directive.operand, directive.end))
          if (c == '\r' || c == '\n')
            spelling += c;
        add(directive.operand, directive.end, std::move(spelling));
      }
      continue;
    }
    const auto name = llvm::StringRef(directive.name);
    if (name == "pragma") {
      if (!llvm::is_contained(snapshot.active_pragmas, directive.hash))
        continue;
      if (directive.Preserve()) {
        retained.push_back({begin, directive.end, {}});
        continue;
      }
    }
    if (name == "include") {
      if (includes) {
        auto skipped =
            llvm::find_if(snapshot.skipped_includes, [&](const auto &item) {
              auto offset = sm_.getFileOffset(item.first);
              return offset >= begin && offset < directive.end;
            });
        if (skipped != snapshot.skipped_includes.end()) {
          retained.push_back({begin, directive.end, {}, skipped->second});
          continue;
        }
      }
      // An include guard may suppress reading the file. A real header
      // instance is identified by this directive's location, not its path.
      for (const auto &[child, _] : originals_) {
        if (child == file)
          continue;
        auto loc = sm_.getExpansionLoc(sm_.getIncludeLoc(child));
        if (loc.isValid() && sm_.getFileID(loc) == file &&
            sm_.getFileOffset(loc) >= begin &&
            sm_.getFileOffset(loc) < directive.end) {
          retained.push_back({begin, directive.end, child});
          break;
        }
      }
      continue;
    }
    if (name.empty() || name == "define" || name == "undef" || name == "if" ||
        name == "ifdef" || name == "ifndef" || name == "elif" ||
        name == "elifdef" || name == "elifndef" || name == "else" ||
        name == "endif" || name == "line" || name == "warning" ||
        name == "error" || directive.pragma == Pragma::Once ||
        directive.pragma == Pragma::Message)
      continue;
    return llvm::createStringError(
        llvm::inconvertibleErrorCode(),
        "%s: [C2TC-UNSUPPORTED] preprocessor directive cannot be normalized",
        directive.hash.printToString(sm_).c_str());
  }
  auto blank = [&](unsigned begin, unsigned end) {
    if (begin < end)
      add(begin, end, Blank(snapshot.text.slice(begin, end)));
  };
  auto discard = [&](unsigned begin, unsigned end) {
    for (const auto &include : retained) {
      if (include.begin >= end)
        break;
      if (include.end <= begin)
        continue;
      blank(begin, include.begin);
      begin = include.end;
    }
    blank(begin, end);
  };
  std::vector<IncludeBoundary> starts;
  std::vector<std::vector<IncludeBoundary>> children;
  for (const auto &include : retained) {
    if (include.content.isInvalid() && !include.skipped)
      continue;
    std::vector<IncludeBoundary> nested;
    auto text = include.skipped
                    ? llvm::Expected<std::string>("")
                    : NormalizePreprocessor(include.content, tokens,
                                            includes ? &nested : nullptr);
    if (!text)
      return text.takeError();
    if (includes) {
      const auto entry = include.skipped
                             ? *include.skipped
                             : *sm_.getFileEntryRefForID(include.content);
      llvm::SmallString<256> path(entry.getName());
      sm_.getFileManager().makeAbsolutePath(path);
      starts.push_back(
          {include.begin,
           std::filesystem::path(path.str().str()).lexically_normal().string(),
           bool(include.skipped), false,
           !include.skipped && llvm::StringRef(*text).trim().empty()});
      for (auto &event : nested)
        ++event.offset; // the leading newline in the replacement
      nested.push_back({static_cast<unsigned>(text->size() + 2), {}});
      children.push_back(std::move(nested));
    }
    add(include.begin, include.end, "\n" + *text + "\n");
  }
  auto finish = [&]() -> llvm::Expected<std::string> {
    if (lines) {
      for (const auto &token : tokens.spelledTokens(file)) {
        auto offset = sm_.getFileOffset(token.location());
        if (offset >= snapshot.text.size())
          break;
        lines->push_back({offset, sm_.getLineNumber(file, offset)});
      }
    }
    auto output =
        Apply(file, edits, includes ? &starts : nullptr, nullptr, lines);
    if (output && includes)
      for (size_t i = 0; i < starts.size(); ++i) {
        includes->push_back(starts[i]);
        for (auto &child : children[i]) {
          child.offset += starts[i].offset;
          includes->push_back(std::move(child));
        }
      }
    return output;
  };
  const bool contributes_tokens =
      llvm::any_of(tokens.expandedTokens(), [&](const auto &token) {
        return sm_.getFileID(sm_.getExpansionLoc(token.location())) == file;
      });
  if (!contributes_tokens) {
    discard(0, snapshot.text.size());
    return finish();
  }
  std::set<std::string> frozen_members;
  std::map<unsigned, std::string> undefs;
  const auto spelled = tokens.spelledTokens(file);
  for (const auto &expansion : tokens.expansionsOverlapping(spelled)) {
    const auto range = clang::syntax::Token::range(
        sm_, expansion.Spelled.front(), expansion.Spelled.back());
    auto begin = range.beginOffset();
    auto end = std::min<unsigned>(range.endOffset(), snapshot.text.size());
    if (begin >= end)
      continue;
    if (expansion.Expanded.empty()) {
      discard(begin, end);
      continue;
    }
    if (range.endOffset() != end)
      return Error("[C2TC-UNSUPPORTED] macro expands across the original input "
                   "boundary");
    std::string text = " ";
    bool member = false;
    for (const auto &token : expansion.Expanded) {
      auto word = token.text(sm_);
      auto loc = token.location();
      // Some system macros expand to a field path ending in their own
      // name (e.g. sa_handler). The normalized path must not expand again.
      if (member && token.kind() == clang::tok::identifier &&
          loc.isMacroID() && sm_.isInSystemHeader(sm_.getSpellingLoc(loc)) &&
          clang::Lexer::getImmediateMacroName(loc, sm_, opts_) == word &&
          frozen_members.insert(word.str()).second) {
        unsigned after = 0;
        for (const auto &item : retained)
          if (item.end <= begin)
            after = item.end;
        undefs[after] += "\n#undef " + word.str() + "\n";
      }
      member = token.kind() == clang::tok::period;
      text += word;
      text += ' ';
    }
    auto original_lines = llvm::count(snapshot.text.slice(begin, end), '\n');
    auto expanded_lines = llvm::count(text, '\n');
    if (original_lines > expanded_lines)
      text.append(original_lines - expanded_lines, '\n');
    add(begin, end, std::move(text));
  }
  for (const auto &[offset, text] : undefs) {
    auto loc = start.getLocWithOffset(offset);
    auto edit = llvm::find_if(edits, [&](const auto &e) {
      return e.range.getBegin() == loc;
    });
    if (edit == edits.end())
      edits.push_back({clang::CharSourceRange::getCharRange(loc, loc), text});
    else
      edit->text.insert(0, text);
  }
  return finish();
}

llvm::Expected<std::string>
Source::IsolatePragmas(clang::FileID file, std::string text,
                       std::vector<IncludeBoundary> *includes,
                       std::vector<DeclarationSpan> *declarations,
                       std::vector<SourceLine> *lines) const {
  auto original = originals_.find(file);
  if (original == originals_.end())
    return Error(
        "[C2TC-INTERNAL] pragma isolation requires a registered input");
  unsigned visibility = 0, diagnostic = 0;
  bool has_diagnostics = false;
  for (const auto &directive :
       Directives(file, original->second.text, sm_, opts_)) {
    if (!directive.Preserve() ||
        !llvm::is_contained(original->second.active_pragmas, directive.hash))
      continue;
    has_diagnostics |= directive.pragma == Pragma::Diagnostic;
    auto &depth =
        directive.pragma == Pragma::Visibility ? visibility : diagnostic;
    if (directive.action == "push")
      ++depth;
    else if (directive.action == "pop") {
      if (depth == 0)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "%s: [C2TC-UNSUPPORTED] unmatched pragma pop cannot be isolated "
            "across translation units",
            directive.hash.printToString(sm_).c_str());
      --depth;
    }
  }
  for (unsigned i = 0; i < visibility; ++i)
    text += "\n#pragma GCC visibility pop\n";
  if (has_diagnostics) {
    constexpr llvm::StringLiteral push = "#pragma clang diagnostic push\n";
    text.insert(0, push.str());
    if (lines)
      for (auto &line : *lines)
        line.offset += push.size();
    if (includes)
      for (auto &event : *includes)
        event.offset += push.size();
    if (declarations)
      for (auto &prototype : *declarations) {
        prototype.begin += push.size();
        prototype.end += push.size();
      }
    for (unsigned i = 0; i <= diagnostic; ++i)
      text += "\n#pragma clang diagnostic pop\n";
  }
  return text;
}

TokenDigest ExpandedTokenDigest(const clang::syntax::TokenBuffer &tokens,
                                llvm::StringRef excluded_buffer) {
  const auto &sm = tokens.sourceManager();
  llvm::DenseMap<clang::FileID, bool> excluded;
  auto rule_file = [&](clang::FileID file) {
    for (; file.isValid();) {
      if (sm.getBufferName(sm.getLocForStartOfFile(file)) == excluded_buffer)
        return true;
      auto parent = sm.getIncludeLoc(file);
      if (parent.isInvalid())
        break;
      file = sm.getFileID(sm.getExpansionLoc(parent));
    }
    return false;
  };
  llvm::SHA256 digest;
  for (const auto &token : tokens.expandedTokens()) {
    if (token.kind() == clang::tok::eof)
      break;
    auto file = sm.getFileID(sm.getExpansionLoc(token.location()));
    auto [it, inserted] = excluded.try_emplace(file, false);
    if (inserted)
      it->second = rule_file(file);
    if (it->second)
      continue;
    auto spelling = token.text(sm);
    digest.update(clang::tok::getTokenName(token.kind()));
    digest.update(":");
    digest.update(std::to_string(spelling.size()));
    digest.update(":");
    digest.update(spelling);
  }
  return digest.final();
}

llvm::Expected<std::string>
Source::Compose(clang::CharSourceRange parent,
                llvm::ArrayRef<SourceEdit> children) const {
  auto located = Locate(parent);
  if (!located)
    return located.takeError();
  return Apply(*located, children, nullptr, nullptr, nullptr);
}

// 先检查所有修改都能做，再一次性生成新文本；任何一处有问题都不返回结果。
llvm::Expected<std::string>
Source::Apply(clang::FileID file, llvm::ArrayRef<SourceEdit> edits,
              std::vector<IncludeBoundary> *includes,
              std::vector<DeclarationSpan> *declarations,
              std::vector<SourceLine> *lines) const {
  auto original = originals_.find(file);
  if (original == originals_.end())
    return Error(
        "[C2TC-INTERNAL] source file has no registered original input");
  return Apply({file, clang::tooling::Range(0, original->second.text.size())},
               edits, includes, declarations, lines);
}

llvm::Expected<std::string>
Source::Apply(LocatedRange parent, llvm::ArrayRef<SourceEdit> edits,
              std::vector<IncludeBoundary> *includes,
              std::vector<DeclarationSpan> *declarations,
              std::vector<SourceLine> *lines) const {
  const auto &snapshot = originals_.find(parent.file)->second;
  std::vector<clang::tooling::Replacement> pending;
  auto path = sm_.getBufferName(sm_.getLocForStartOfFile(parent.file));
  const unsigned begin = parent.bytes.getOffset();
  const unsigned end = begin + parent.bytes.getLength();
  for (const auto &edit : edits) {
    auto located = Locate(edit.range);
    if (!located)
      return located.takeError();
    // 同一个头文件可以被 include 两次，Clang
    // 给两次读取分配不同编号，不能只比路径。
    if (located->file != parent.file)
      return Error("[C2TC-INTERNAL] edit belongs to a different file instance");
    auto offset = located->bytes.getOffset();
    auto length = located->bytes.getLength();
    if (offset < begin || offset + length > end)
      return Error("[C2TC-INTERNAL] edit is outside its parent range");
    // A whole declaration/expression rewrite may swallow a pragma between
    // its tokens. Only composition that retains each directive is safe.
    size_t retained = 0;
    for (const auto &pragma : snapshot.preserved_pragmas) {
      auto first = pragma.getOffset(), last = first + pragma.getLength();
      if (offset >= last || offset + length <= first)
        continue;
      auto spelling = snapshot.text.substr(first, pragma.getLength());
      auto match = llvm::StringRef(edit.text).find(spelling, retained);
      if (offset > first || offset + length < last ||
          match == std::string::npos)
        return Error("[C2TC-UNSUPPORTED] rewrite would discard or split a "
                     "preserved pragma");
      retained = match + spelling.size();
    }
    pending.emplace_back(path, offset - begin, length, edit.text);
  }
  // 按它们在原文中的先后顺序排列，方便检查两处修改有没有碰到同一段文字。
  llvm::sort(pending, [](const auto &a, const auto &b) {
    return a.getOffset() < b.getOffset();
  });
  // 例如既要替换整个 a + b，又要单独替换 b，这两项不能一起交给这里。
  // 同一点插入 "x" 和 "y" 也要先定好顺序，合成一次插入。
  // 即使底层工具能自动合并某些情况，这里也要求调用方先决定最终要写什么。
  for (size_t i = 1; i < pending.size(); ++i) {
    const auto &previous = pending[i - 1];
    auto offset = pending[i].getOffset();
    if (offset == previous.getOffset() ||
        offset < previous.getOffset() + previous.getLength())
      return Error("[C2TC-INTERNAL] overlapping edits or same-point insertions "
                   "require composition");
  }
  if (includes) {
    auto edit = pending.begin();
    int64_t shift = 0;
    for (auto &event : *includes) {
      while (edit != pending.end() && edit->getOffset() < event.offset) {
        if (edit->getOffset() + edit->getLength() > event.offset)
          return Error("[C2TC-UNSUPPORTED] cannot split a source rewrite "
                       "across an include");
        shift += int64_t(edit->getReplacementText().size()) - edit->getLength();
        ++edit;
      }
      event.offset += shift;
    }
  }
  if (declarations) {
    auto edit = pending.begin();
    int64_t shift = 0;
    auto update = [&](unsigned &offset) {
      while (edit != pending.end() && edit->getOffset() < offset) {
        if (edit->getOffset() + edit->getLength() > offset)
          return false;
        shift += int64_t(edit->getReplacementText().size()) - edit->getLength();
        ++edit;
      }
      offset += shift;
      return true;
    };
    for (auto &prototype : *declarations)
      if (!update(prototype.begin) || !update(prototype.end))
        return Error("[C2TC-UNSUPPORTED] cannot split a source rewrite across "
                     "a declaration");
  }
  if (lines) {
    auto edit = pending.begin();
    int64_t shift = 0;
    auto keep = lines->begin();
    for (auto line : *lines) {
      while (edit != pending.end() &&
             edit->getOffset() + edit->getLength() <= line.offset) {
        shift += int64_t(edit->getReplacementText().size()) - edit->getLength();
        ++edit;
      }
      // A replacement may be expanded tokens or synthetic text. Keep
      // locations only for tokens copied from the original C file.
      if (edit == pending.end() || line.offset < edit->getOffset()) {
        line.offset += shift;
        *keep++ = line;
      }
    }
    lines->erase(keep, lines->end());
  }
  clang::tooling::Replacements replacements;
  for (const auto &edit : pending)
    if (auto error = replacements.add(edit))
      return std::move(error);
  return clang::tooling::applyAllReplacements(
      snapshot.text.substr(begin, parent.bytes.getLength()), replacements);
}
} // namespace cpp2rust::converter2
