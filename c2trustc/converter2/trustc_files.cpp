#include "converter2/trustc_files.h"

#include <clang/Lex/Lexer.h>

#include <algorithm>
#include <set>

namespace cpp2rust::converter2 {
namespace fs = std::filesystem;

llvm::Error TrustCFiles::Add(const fs::path &main, llvm::StringRef text,
                             llvm::ArrayRef<IncludeBoundary> includes,
                             llvm::ArrayRef<HeaderPrototype> prototypes,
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
  auto finish = [&]() -> llvm::Error {
    auto frame = std::move(stack.back());
    stack.pop_back();
    if (frame.repeated && !CompatibleHeaderVariants(frame.parts, {})) {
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
          "header has different translated contents across inputs: %s",
          frame.path.string().c_str());
    }
    return llvm::Error::success();
  };
  auto append_text = [&](unsigned begin, unsigned end) {
    auto first =
        std::ranges::lower_bound(lines, begin, {}, &SourceLine::offset);
    auto last = std::lower_bound(
        first, lines.end(), end,
        [](const auto &mark, unsigned limit) { return mark.offset < limit; });
    stack.back().AppendText(text.slice(begin, end), {first, last}, begin);
  };
  unsigned start = 0;
  auto prototype = prototypes.begin();
  auto append = [&](unsigned end) -> llvm::Error {
    while (prototype != prototypes.end() && prototype->begin < end) {
      if (prototype->begin < start || prototype->end > end)
        return llvm::createStringError(
            "a header prototype crosses a source boundary");
      append_text(start, prototype->begin);
      stack.back().parts.emplace_back(
          PrototypeSpelling{prototype->signature,
                            text.slice(prototype->begin, prototype->end).str(),
                            prototype->default_visibility});
      start = prototype++->end;
    }
    append_text(start, end);
    start = end;
    return llvm::Error::success();
  };
  for (const auto &event : includes) {
    if (auto error = append(event.offset))
      return error;
    if (event.path.empty()) {
      if (auto error = finish())
        return error;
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
  // Only complete extern prototypes marked by Clang can vary.
  auto skeleton = [&](llvm::ArrayRef<InputPart> parts) {
    std::vector<InputPart> output;
    std::string text;
    auto append = [&] {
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
    };
    for (const auto &part : parts) {
      if (const auto *source = std::get_if<Spelling>(&part))
        text += source->text;
      else if (const auto *child = std::get_if<fs::path>(&part);
               child && !IsEmptyInclude(*child)) {
        append();
        output.emplace_back(*child);
      }
    }
    append();
    return output;
  };
  auto has_line_splice = [](const auto &part) {
    const auto *text = std::get_if<Spelling>(&part);
    return text && (text->text.find("\\\n") != std::string::npos ||
                    text->text.find("\\\r\n") != std::string::npos);
  };
  return llvm::none_of(a, has_line_splice) &&
         llvm::none_of(b, has_line_splice) && skeleton(a) == skeleton(b);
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

llvm::Error TrustCFiles::Compose() {
  root_ = units_.front().parent_path();
  for (const auto &[path, parts] : inputs_) {
    if (path.root_path() != root_.root_path())
      return llvm::createStringError(
          "project files have no common source directory");
    while (*path.lexically_relative(root_).begin() == "..")
      root_ = root_.parent_path();
    for (const auto &part : parts)
      if (auto *child = std::get_if<fs::path>(&part);
          child && !inputs_.contains(*child))
        return llvm::createStringError("missing source for included file: %s",
                                       child->string().c_str());
  }
  std::set<fs::path> targets;
  for (const auto &[path, _] : inputs_)
    if (!targets.insert(Target(path)).second)
      return llvm::createStringError(
          "file names map to the same TrustC output: %s",
          Target(path).string().c_str());
  for (const auto &unit : units_)
    Append(unit);
  return llvm::Error::success();
}
} // namespace cpp2rust::converter2
