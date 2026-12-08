#pragma once

// handle kind 的表示适配：borrow 投影、owned adopt 和返回。
// ownership/access 的组合逻辑留在 engine；这里只处理具体 handle 表示。

#include <clang/AST/Type.h>

#include <optional>
#include <string>
#include <vector>

#include "protocols/types.h"

namespace cpp2rust::protocols {

struct HandleOps {
  std::string representation;
  std::string raw_type;
  std::string raw_field;
  std::string adopt;

  // 借用时怎么取 raw：deref_expr 通常是 "guard.deref()"，结果如 "->raw"。
  std::string BorrowRaw(const std::string &deref_expr) const;

  // 是否支持 owned 返回/出参；要求有 representation 和非空 adopt。
  bool SupportsOwnedOut() const;

  // 出参与返回值共用：把原生拥有者接入既有包装值，赋给初始为空的 result。
  std::optional<std::vector<std::string>>
  OwnedValue(const std::string &raw_expr, const std::string &result) const;
};

// type 本身就是 handle 类型，返回可直接生成代码的 HandleOps：
//   FILE* -> HandleTypeEntry{representation=CFile, raw=raw}
//         -> HandleOps{representation, raw_type="FILE *", raw_field, adopt}
std::optional<HandleOps> FindHandleOps(const HandleRegistry &handles,
                                       clang::QualType type);

// type 是指向 handle 的指针；先剥一层再查表：
//   FILE** -> FILE* -> HandleTypeEntry{representation=CFile, raw=raw}
//          -> HandleOps{representation, raw_type="FILE *", raw_field, adopt}
// 只用于 owned handle 出参，要求 SupportsOwnedOut()。
std::optional<HandleOps> FindHandleOutOps(const HandleRegistry &handles,
                                          clang::QualType type);

} // namespace cpp2rust::protocols
