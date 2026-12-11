#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <llvm/Support/Error.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cpp2rust {

enum class Model { kUnsafe, kRefCount };
std::filesystem::path DefaultRulesDirectory();

struct SourceLineFiles {
  std::string marker;
  std::vector<std::string> paths;
};

std::string TranspileSrc(std::string_view cc_code, Model model,
                         const std::vector<std::string_view> &cxx_flags,
                         const std::string &rules_dir,
                         std::string_view filename,
                         SourceLineFiles *source_lines = nullptr);
llvm::Expected<std::string>
TranspileDir(std::string_view build_dir, Model model,
             const std::string &rules_dir,
             SourceLineFiles *source_lines = nullptr);

using TrustCOutputs = std::map<std::filesystem::path, std::string>;
llvm::Expected<TrustCOutputs>
TranspileFiles(std::string_view build_dir, const std::string &rules_dir,
               SourceLineFiles *source_lines = nullptr);

struct ProjectTranslation {
  TrustCOutputs outputs;
  std::vector<std::pair<std::filesystem::path, std::string>> failures;
  std::size_t translated = 0;
};

llvm::Expected<ProjectTranslation>
TranspileAllFiles(std::string_view build_dir,
                  const std::filesystem::path &source_root,
                  const std::filesystem::path &output_dir,
                  const std::string &rules_dir,
                  SourceLineFiles *source_lines = nullptr);

} // namespace cpp2rust
