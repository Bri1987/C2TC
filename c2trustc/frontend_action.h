#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/ADT/StringMap.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "converter2/source.h"

namespace cpp2rust {
class FrontendAction : public clang::ASTFrontendAction {
public:
  // 一次实际读入的用户文件；主文件只包含追加规则前的原文。
  struct Input {
    clang::FileID file;
    llvm::StringRef original;
    clang::SourceLocation first_macro;
    std::vector<converter2::SystemInclude> system_includes;
    clang::SourceLocation pragma_operator;
    std::vector<clang::SourceLocation> active_pragmas;
    std::vector<std::pair<clang::SourceLocation, clang::FileEntryRef>>
        skipped_includes;
  };
  using Inputs = std::vector<Input>;
  // 创建 Consumer 时安装该引擎的规则处理器。inputs 随解析补入用户头文件；
  // Consumer 可在解析结束时读取它，不能把引用留到前端销毁之后。
  using CreateConsumer = std::function<std::unique_ptr<clang::ASTConsumer>(
      clang::CompilerInstance &, const Inputs &)>;

  // 保存引擎提供的 Consumer 创建函数和规则 pragma 名称。
  FrontendAction(CreateConsumer create_consumer, std::string pragma_name);

private:
  // 读取并保存原文，再追加规则加载 pragma。
  bool BeginInvocation(clang::CompilerInstance &ci) override;
  // 记下解析时实际进入的用户头文件，跳过系统头与规则缓冲。
  bool BeginSourceFileAction(clang::CompilerInstance &ci) override;
  // 登记主文件原文，再让所选引擎创建 Consumer。
  std::unique_ptr<clang::ASTConsumer>
  CreateASTConsumer(clang::CompilerInstance &ci, llvm::StringRef file) override;

  CreateConsumer create_consumer_;
  std::string pragma_name_;
  llvm::StringMap<std::string> originals_;
  Inputs inputs_;
};

// 共用一套解析流程，每个输入文件分别建立 Action 和 Consumer。
class FrontendActionFactory : public clang::tooling::FrontendActionFactory {
public:
  // 接收引擎提供的接线函数；任务资源须活到整个前端执行结束。
  FrontendActionFactory(FrontendAction::CreateConsumer create_consumer,
                        std::string pragma_name)
      : create_consumer_(std::move(create_consumer)),
        pragma_name_(std::move(pragma_name)) {}

  std::unique_ptr<clang::FrontendAction> create() override {
    return std::make_unique<FrontendAction>(create_consumer_, pragma_name_);
  }

private:
  FrontendAction::CreateConsumer create_consumer_;
  std::string pragma_name_;
};
} // namespace cpp2rust
