#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/ASTConsumer.h>
#include <clang/AST/ASTContext.h>

#include <functional>
#include <utility>

namespace cpp2rust {
class ASTConsumer : public clang::ASTConsumer {
public:
  // 在 Clang 完成解析后执行指定处理；捕获的任务资源和前端状态须仍然有效。
  explicit ASTConsumer(std::function<void(clang::ASTContext &)> process)
      : process_(std::move(process)) {}

  void HandleTranslationUnit(clang::ASTContext &ctx) override { process_(ctx); }

private:
  std::function<void(clang::ASTContext &)> process_;
};
} // namespace cpp2rust
