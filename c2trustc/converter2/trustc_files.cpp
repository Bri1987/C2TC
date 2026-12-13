#include "converter2/trustc_files.h"

#include <clang/Lex/Lexer.h>

#include <algorithm>
#include <set>

namespace cpp2rust::converter2 {
namespace fs = std::filesystem;

namespace {
std::string RecordTokens(const std::string &text) {
  clang::LangOptions language;
  language.LineComment = true;
  language.Digraphs = true;
  const auto start = clang::SourceLocation::getFromRawEncoding(1);
  clang::Lexer lexer(start, language, text.data(), text.data(),
                     text.data() + text.size());
  std::string key("tokens");
  clang::Token token;
  for (lexer.LexFromRawLexer(token); token.isNot(clang::tok::eof);
       lexer.LexFromRawLexer(token)) {
    if (token.isOneOf(clang::tok::hash, clang::tok::unknown))
      return "source" + text;
    auto offset = token.getLocation().getRawEncoding() - start.getRawEncoding();
    key.append(text, offset, token.getLength());
    key.push_back('\0');
  }
  return key;
}
} // namespace

void TrustCFiles::CountIncludes(llvm::ArrayRef<IncludeBoundary> includes) {
  std::set<fs::path> seen;
  for (const auto &event : includes)
    if (!event.path.empty() && !event.skipped && seen.insert(event.path).second)
      ++include_counts_[event.path];
}

llvm::Error TrustCFiles::Add(const fs::path &main, llvm::StringRef text,
                             llvm::ArrayRef<IncludeBoundary> includes,
                             llvm::ArrayRef<DeclarationSpan> declarations,
                             llvm::ArrayRef<SourceLine> lines) {
  struct Frame {
    fs::path path;
    std::vector<InputPart> parts;
    bool skipped = false;
    bool inline_in_unit = false;
    bool repeated = false;
    bool empty = false;

    void AppendText(llvm::StringRef text, llvm::ArrayRef<SourceLine> lines,
                    unsigned offset) {
      if (parts.empty() || !std::holds_alternative<Spelling>(parts.back()))
        parts.emplace_back(Spelling{});
      auto &tail = std::get<Spelling>(parts.back());
      for (auto line : lines) {
        line.offset = tail.text.size() + (line.offset - offset);
        tail.lines.push_back(line);
      }
      tail.text += text;
    }
  };
  std::vector<Frame> stack = {{main, {}}};
  std::set<fs::path> entered = {main};
  // A header may include system headers before its own include guard.
  // Reusing its first occurrence is safe only for a matching include prefix,
  // without declarations or a reconfigurable assert.h.
  auto repeated_prefix = [&](const Frame &frame) {
    auto first = inputs_.find(frame.path);
    if (frame.parts.size() != 1 || first == inputs_.end() ||
        first->second.empty())
      return false;
    auto *repeat = std::get_if<Spelling>(&frame.parts.front());
    auto *original = std::get_if<Spelling>(&first->second.front());
    if (!repeat || !original)
      return false;
    auto prefix = llvm::StringRef(repeat->text).trim();
    auto full = llvm::StringRef(original->text).trim();
    if (!full.consume_front(prefix))
      return false;
    for (auto line : llvm::split(prefix, '\n')) {
      auto directive = line.trim();
      if (!directive.empty() &&
          (!directive.consume_front("#include <") ||
           !directive.consume_back(">") || directive == "assert.h"))
        return false;
    }
    return true;
  };
  auto finish = [&]() -> llvm::Error {
    auto frame = std::move(stack.back());
    stack.pop_back();
    if (frame.repeated && repeated_prefix(frame))
      frame.skipped = true;
    if (frame.repeated && !frame.skipped &&
        !CompatibleHeaderVariants(frame.parts, {})) {
      if (frame.empty)
        return llvm::Error::success();
      // The first occurrence provides the shared interface. Later macro
      // instantiations belong at their original positions in this unit.
      frame.inline_in_unit = true;
    }
    if (!stack.empty() && !frame.inline_in_unit) {
      const bool redundant =
          (frame.skipped || frame.repeated) &&
          llvm::is_contained(stack.back().parts, InputPart(frame.path));
      if (!redundant)
        stack.back().parts.emplace_back(frame.path);
    }
    if (frame.skipped)
      return llvm::Error::success();
    if (frame.inline_in_unit || frame.repeated) {
      for (auto &part : frame.parts) {
        if (auto *text = std::get_if<Spelling>(&part))
          stack.back().AppendText(text->text, text->lines, 0);
        else
          stack.back().parts.push_back(std::move(part));
      }
      return llvm::Error::success();
    }
    auto [it, fresh] = inputs_.try_emplace(frame.path, std::move(frame.parts));
    if (!fresh && it->second != frame.parts) {
      auto &existing = it->second;
      if (CompatibleHeaderVariants(existing, frame.parts)) {
        if (HasAllPrototypes(existing, frame.parts))
          return llvm::Error::success();
        if (HasAllPrototypes(frame.parts, existing)) {
          existing = std::move(frame.parts);
          return llvm::Error::success();
        }
      }
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "header has different translated contents across inputs: %s",
          frame.path.string().c_str());
    }
    return llvm::Error::success();
  };
  Frame definitions;
  auto append_text = [&](Frame &frame, unsigned begin, unsigned end) {
    auto first =
        std::ranges::lower_bound(lines, begin, {}, &SourceLine::offset);
    auto last = std::lower_bound(
        first, lines.end(), end,
        [](const auto &mark, unsigned limit) { return mark.offset < limit; });
    frame.AppendText(text.slice(begin, end), {first, last}, begin);
  };
  unsigned start = 0;
  auto declaration = declarations.begin();
  auto append = [&](unsigned end) -> llvm::Error {
    while (declaration != declarations.end() && declaration->begin < end) {
      if (declaration->begin < start || declaration->end > end)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "a declaration crosses a source boundary");
      append_text(stack.back(), start, declaration->begin);
      auto spelling = text.slice(declaration->begin, declaration->end);
      if (declaration->kind == DeclarationSpan::UnitDefinition) {
        // A macro can enable an external definition in just one
        // includer. Emit it once in that unit, after the header's types.
        if (include_counts_[stack.back().path] > 1) {
          append_text(definitions, declaration->begin, declaration->end);
          definitions.AppendText("\n", {}, 0);
        } else {
          append_text(stack.back(), declaration->begin, declaration->end);
        }
      } else if (declaration->kind == DeclarationSpan::SharedRecord)
        stack.back().parts.emplace_back(
            RecordSpelling{declaration->signature, spelling.str()});
      else
        stack.back().parts.emplace_back(
            PrototypeSpelling{declaration->signature, spelling.str(),
                              declaration->default_visibility});
      start = declaration++->end;
    }
    append_text(stack.back(), start, end);
    start = end;
    return llvm::Error::success();
  };
  for (const auto &event : includes) {
    if (auto error = append(event.offset))
      return error;
    if (event.path.empty()) {
      if (auto error = finish())
        return error;
      if (stack.size() == 1 && !definitions.parts.empty()) {
        stack.front().parts.push_back(std::move(definitions.parts.front()));
        definitions.parts.clear();
      }
    } else {
      fs::path path(event.path);
      const bool repeated = !event.inline_in_unit && !event.skipped &&
                            !entered.insert(path).second;
      stack.push_back({std::move(path),
                       {},
                       event.skipped,
                       event.inline_in_unit,
                       repeated,
                       event.empty});
    }
  }
  if (auto error = append(text.size()))
    return error;
  units_.push_back(main);
  return finish();
}

bool TrustCFiles::IsEmptyInclude(const fs::path &path) const {
  auto input = inputs_.find(path);
  if (input == inputs_.end())
    return false;
  return llvm::all_of(input->second, [](const InputPart &part) {
    const auto *spelling = std::get_if<Spelling>(&part);
    if (!spelling)
      return false;
    const auto *text = &spelling->text;
    clang::LangOptions language;
    language.LineComment = true;
    auto location = clang::SourceLocation::getFromRawEncoding(1);
    clang::Lexer lexer(location, language, text->data(), text->data(),
                       text->data() + text->size());
    clang::Token token;
    lexer.LexFromRawLexer(token);
    return token.is(clang::tok::eof);
  });
}

bool TrustCFiles::CompatibleHeaderVariants(llvm::ArrayRef<InputPart> a,
                                           llvm::ArrayRef<InputPart> b) const {
  // Preserve the same definitions, includes and preprocessing directives.
  // Only complete extern declarations marked by Clang can vary.
  auto skeleton = [&](llvm::ArrayRef<InputPart> parts)
      -> std::optional<std::vector<InputPart>> {
    std::vector<InputPart> output;
    std::string text;
    auto append = [&] {
      // Normalization can leave an isolated splice from an inactive
      // directive. A splice on a line with content still affects lexing.
      for (auto line : llvm::split(llvm::StringRef(text), '\n')) {
        auto before_splice = line;
        before_splice.consume_back("\r");
        if (line.end() == text.data() + text.size() ||
            !before_splice.consume_back("\\"))
          continue;
        if (!before_splice.trim().empty())
          return false;
        text[before_splice.end() - text.data()] = ' ';
      }
      clang::LangOptions language;
      language.LineComment = true;
      auto location = clang::SourceLocation::getFromRawEncoding(1);
      clang::Lexer lexer(location, language, text.data(), text.data(),
                         text.data() + text.size());
      lexer.SetCommentRetentionState(true);
      clang::Token token;
      do {
        lexer.LexFromRawLexer(token);
        if (token.isNot(clang::tok::comment))
          continue;
        const auto begin =
            token.getLocation().getRawEncoding() - location.getRawEncoding();
        for (unsigned i = begin; i < begin + token.getLength(); ++i)
          if (text[i] != '\n')
            text[i] = ' ';
      } while (token.isNot(clang::tok::eof));
      for (auto line : llvm::split(llvm::StringRef(text), '\n')) {
        if (!line.trim().empty()) {
          if (output.empty() ||
              !std::holds_alternative<Spelling>(output.back()))
            output.emplace_back(Spelling{});
          auto &tail = std::get<Spelling>(output.back()).text;
          tail.append(line.data(), line.size());
          tail += '\n';
        }
      }
      text.clear();
      return true;
    };
    for (const auto &part : parts) {
      if (const auto *source = std::get_if<Spelling>(&part))
        text += source->text;
      else if (const auto *record = std::get_if<RecordSpelling>(&part))
        text += record->text;
      else if (const auto *child = std::get_if<fs::path>(&part);
               child && !IsEmptyInclude(*child)) {
        if (!append())
          return std::nullopt;
        output.emplace_back(*child);
      }
    }
    if (!append())
      return std::nullopt;
    return output;
  };
  auto first = skeleton(a);
  return first && first == skeleton(b);
}

bool TrustCFiles::HasAllPrototypes(llvm::ArrayRef<InputPart> candidate,
                                   llvm::ArrayRef<InputPart> other) {
  std::set<std::pair<llvm::StringRef, bool>> signatures;
  for (const auto &part : candidate)
    if (const auto *function = std::get_if<PrototypeSpelling>(&part))
      signatures.emplace(function->signature, function->default_visibility);
  return llvm::all_of(other, [&](const auto &part) {
    const auto *function = std::get_if<PrototypeSpelling>(&part);
    // An exported declaration also satisfies a consumer's plain prototype.
    return !function ||
           signatures.contains(
               {function->signature, function->default_visibility}) ||
           signatures.contains({function->signature, true});
  });
}

fs::path TrustCFiles::Target(const fs::path &input) const {
  auto path = input.lexically_relative(root_);
  return path.replace_extension(path.extension() == ".c" ? ".tc" : ".th");
}

void TrustCFiles::Append(const fs::path &input) {
  auto target = Target(input);
  auto [it, fresh] = files_.try_emplace(target);
  if (!fresh)
    return;
  for (const auto &part : inputs_.at(input)) {
    if (const auto *text = std::get_if<Spelling>(&part)) {
      it->second.emplace_back(
          clang::tooling::Range(source_.size(), text->text.size()));
      for (auto line : text->lines) {
        line.offset += source_.size();
        lines_.push_back(line);
      }
      source_ += text->text;
    } else if (const auto *prototype = std::get_if<PrototypeSpelling>(&part)) {
      it->second.emplace_back(
          clang::tooling::Range(source_.size(), prototype->text.size()));
      source_ += prototype->text;
    } else if (const auto *record = std::get_if<RecordSpelling>(&part)) {
      // Analyze matching definitions once and emit one per independent file.
      auto [shared, first] = shared_records_.try_emplace(
          std::make_pair(record->name, RecordTokens(record->text)),
          source_.size(), record->text.size());
      it->second.emplace_back(shared->second);
      if (first)
        source_ += record->text;
    } else {
      const auto &child = std::get<fs::path>(part);
      it->second.emplace_back(
          Target(child).lexically_relative(target.parent_path()));
      Append(child);
    }
    // Keep tokens and preprocessor directives on opposite sides independent.
    source_ += '\n';
  }
}

llvm::Error TrustCFiles::Compose(llvm::ArrayRef<unsigned> entries,
                                 unsigned selected) {
  files_.clear();
  lines_.clear();
  source_.clear();
  shared_records_.clear();
  if (root_.empty())
    root_ = units_.front().parent_path();
  for (const auto &[path, parts] : inputs_) {
    if (path.root_path() != root_.root_path())
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "project files have no common source directory");
    while (*path.lexically_relative(root_).begin() == "..")
      root_ = root_.parent_path();
    for (const auto &part : parts)
      if (auto *child = std::get_if<fs::path>(&part);
          child && !inputs_.contains(*child))
        return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                       "missing source for included file: %s",
                                       child->string().c_str());
  }
  std::set<fs::path> targets;
  for (const auto &[path, _] : inputs_)
    if (!targets.insert(Target(path)).second)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "file names map to the same TrustC output: %s",
          Target(path).string().c_str());
  for (unsigned i = 0; i < units_.size(); ++i)
    if (i == selected || !std::ranges::binary_search(entries, i))
      Append(units_[i]);
  return llvm::Error::success();
}
} // namespace cpp2rust::converter2
