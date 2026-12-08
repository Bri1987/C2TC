#pragma once

#include <clang/AST/ASTContext.h>
#include <clang/AST/Expr.h>

#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cpp2rust::rule_call {
// Match a function reference by presenting its prototype as a call.
inline clang::CallExpr *
MakePrototypeCall(const clang::FunctionDecl &decl,
                  const clang::FunctionProtoType &proto) {
  auto &ctx = decl.getASTContext();
  auto loc = decl.getLocation();
  std::vector<clang::Expr *> args;
  auto *function = const_cast<clang::FunctionDecl *>(&decl);
  for (unsigned i = 0; i < proto.getNumParams(); ++i) {
    auto type = proto.getParamType(i).getUnqualifiedType();
    auto *param = clang::ParmVarDecl::Create(
        ctx, function, loc, loc,
        &ctx.Idents.get("__c2tc_rule_arg" + std::to_string(i)), type,
        ctx.getTrivialTypeSourceInfo(type), clang::SC_None, nullptr);
    args.push_back(new (ctx) clang::DeclRefExpr(ctx, param, false, type,
                                                clang::VK_PRValue, loc));
  }
  auto *callee = new (ctx) clang::DeclRefExpr(
      ctx, function, false, decl.getType(), clang::VK_LValue, loc);
  return clang::CallExpr::Create(ctx, callee, args, proto.getReturnType(),
                                 clang::VK_PRValue, loc, {});
}

// A typed shortcut is valid only for the loaded rule with this exact call
// body. Custom argument handling still goes through normal rule generation.
template <typename Text, typename Placeholder, typename Rule>
bool MatchesUnaryCall(const Rule *rule, std::string_view header,
                      std::string_view function) {
  if (!rule || rule->include != header || !rule->is_function_call ||
      rule->body.size() != 3)
    return false;
  const auto *open = std::get_if<Text>(&rule->body[0]);
  const auto *arg = std::get_if<Placeholder>(&rule->body[1]);
  const auto *close = std::get_if<Text>(&rule->body[2]);
  return open && open->text == std::string(function) + "(" && arg &&
         arg->n == 0 && close && close->text == ")";
}

struct RuleBinding {
  std::string declaration;
  // An empty name needs no cleanup, for example a consumed argument.
  std::string name;
};

// Save the result before releasing the bindings in reverse order. The target
// macros handle both void and owned results.
inline std::string WrapRuleBindings(const std::string &result,
                                    std::span<const RuleBinding> bindings,
                                    const std::string &name) {
  if (bindings.empty())
    return result;
  std::string text = "({ ";
  for (const auto &binding : bindings)
    text += binding.declaration + " ";
  const auto type = name + "_call";
  const auto storage = name + "_storage";
  const auto value = name + "_value";
  text += "typedef __typeof__(" + result + ") " + type + "; ";
  text += "typedef __typeof__(C2TC_RULE_CAPTURE((*((" + type +
          " *_Borrow)nullptr)), " + type + ")) " + storage + "; ";
  text += storage + " " + value + " = C2TC_RULE_CAPTURE((" + result + "), " +
          type + "); ";
  for (auto it = bindings.rbegin(); it != bindings.rend(); ++it)
    if (!it->name.empty())
      text += "c2tc_discard<__typeof__(" + it->name + ")>(" + it->name + "); ";
  return text + "C2TC_RULE_FINISH(" + value + ", " + type + ", " + storage +
         "); })";
}
} // namespace cpp2rust::rule_call
