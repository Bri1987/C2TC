#include <llvm/Support/FormatVariadic.h>

#include <utility>

#include "converter2/ast_helpers.h"
#include "converter2/emit/emitter.h"
#include "converter2/rules/registry.h"
#include "protocols/emit.h"
#include "rule_call.h"

namespace cpp2rust::converter2::emit {
void SupportCollector::UseSharedDefinitions(std::set<std::string> &definitions,
                                            bool included) {
  shared_support_ = &definitions;
  included_ = included;
}

void SupportCollector::RequireHeader(std::string_view header) {
  headers_.insert(header);
}

void SupportCollector::RequireByteSize(uint64_t size) {
  byte_sizes_.insert(size);
}

void SupportCollector::RequireOpaqueType(std::string type) {
  opaque_types_.insert(std::move(type));
}

void SupportCollector::AddFunctionTypeForward(std::string declaration) {
  function_type_forwards_.insert(std::move(declaration));
}

void SupportCollector::AddFunctionTypedef(std::string definition) {
  function_typedefs_.push_back(std::move(definition));
}

void SupportCollector::AddPrivateReprDeclaration(std::string declaration) {
  private_repr_declarations_.insert(std::move(declaration));
}

bool SupportCollector::HasRuleFunctionWrapper(const std::string &name) const {
  return rule_function_wrappers_.contains(name);
}

void SupportCollector::AddRuleFunctionWrapper(std::string name,
                                              std::string definition) {
  rule_function_wrappers_.emplace(std::move(name), std::move(definition));
}

// Included files can instantiate the same generated helper as their caller.
std::string SupportCollector::DefineOnce(const std::string &name,
                                         std::string definition) const {
  if (!shared_support_ || (!included_ && !shared_support_->contains(name)))
    return definition;
  shared_support_->insert(name);
  auto guard = "__C2TC_DEFINED_" + name;
  return "\n#ifndef " + guard + "\n#define " + guard + "\n" + definition +
         "#endif\n";
}

std::string SupportCollector::RenderPreamble() const {
  std::string output = "#include \"rc.th\"\n";
  for (auto header : headers_)
    if (header != "rc.th")
      output += llvm::formatv("#include \"{0}\"\n", header).str();
  for (auto size : byte_sizes_)
    output += DefineOnce(
        "ByteSize_" + std::to_string(size),
        llvm::formatv("C2TC_DEFINE_BYTE_SIZE(__c2tc_ByteSize_{0}, {1})\n", size,
                      size)
            .str());
  for (const auto &type : opaque_types_)
    output += DefineOnce("opaque_" + IdentifierStem(type),
                         type + " { unsigned char __c2tc_opaque; };\n");
  for (const auto &decl : function_type_forwards_)
    output += decl;
  for (const auto &decl : private_repr_declarations_)
    output += decl;
  for (const auto &decl : function_typedefs_)
    output += decl;
  for (const auto &[name, wrapper] : rule_function_wrappers_)
    output += DefineOnce(name, wrapper);
  return output;
}

std::optional<std::filesystem::path>
Emitter::PrivatePointeeOwner(clang::QualType pointee) {
  if (!private_reprs_)
    return std::nullopt;
  const auto *record = pointee->getAsRecordDecl();
  const auto *definition = record ? record->getDefinition() : nullptr;
  if (!definition || !record->getDeclContext()->isTranslationUnit() ||
      !OwnedRecord(pointee))
    return std::nullopt;
  const auto &sm = names_.context().getSourceManager();
  const auto loc = definition->getLocation();
  if (!sm.isWrittenInMainFile(loc))
    return std::nullopt;
  auto file = private_reprs_->source_files.upper_bound(sm.getFileOffset(loc));
  if (file == private_reprs_->source_files.begin())
    return std::nullopt;
  const auto &including =
      private_reprs_->including_files.at(std::prev(file)->second);
  if (including.contains(output_path_))
    return std::nullopt;
  // A probe is discarded after --all-files. It can host definitions for
  // probe-only headers, but must never displace a linkable implementation.
  std::optional<std::filesystem::path> probe;
  for (const auto &path : including) {
    if (path.extension() != ".tc")
      continue;
    if (!private_reprs_->layout.IsProbe(path))
      return path;
    probe = path;
  }
  return probe;
}

// Roots are emitted in source order. Define each native boundary before
// its first global initializer or function body, using the same generator.
llvm::Expected<std::string>
Emitter::BoundaryDefinitions(llvm::ArrayRef<BoundaryUse> uses) {
  std::string text;
  for (const auto &call : uses) {
    if (!boundary_wrappers_.insert(protocols::WrapperName(*call.function))
             .second)
      continue;
    auto wrapper = protocols::EmitWrapper(
        *call.function, call.roles,
        protocols::HandleRegistry(call.contracts->handle_types()),
        [this](clang::QualType type) { return GetUnboxedTypeAsString(type); });
    if (!wrapper)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "[C2TC-UNSUPPORTED] cannot emit boundary contract for %s",
          call.function->getNameAsString().c_str());
    support_.RequireHeader("libc2tc.th");
    text += support_.DefineOnce(protocols::WrapperName(*call.function),
                                wrapper->text + '\n');
  }
  return text;
}

// Same addressable wrapper as Converter::GetRuleFunctionRefName. Render
// the selected rule with the wrapper's parameters as its actual arguments.
llvm::Expected<std::string>
Emitter::GetRuleFunctionRefName(const MappedExpression &use) {
  const auto &fn = *use.function_value;
  auto name = "__c2tc_rule_function_" + fn.getNameAsString();
  if (support_.HasRuleFunctionWrapper(name))
    return name;
  const auto &proto = *fn.getType()->castAs<clang::FunctionProtoType>();
  std::string parameters;
  std::vector<RuleArgument> args;
  for (auto type : proto.param_types()) {
    if (!parameters.empty())
      parameters += ", ";
    auto argument = "__c2tc_rule_arg" + std::to_string(args.size());
    parameters += GetUnboxedTypeAsString(type) + ' ' + argument;
    args.push_back({type, std::move(argument)});
  }
  std::vector<rule_call::RuleBinding> bindings;
  if (proto.isVariadic()) {
    if (!parameters.empty())
      parameters += ", ";
    parameters += VariadicPackType() + " __c2tc_va_pack";
    if (use.rule->usesVaArgs()) {
      // Only a function pointer wrapper receives a pack of unknown length.
      support_.RequireHeader("va_args.th");
      bindings.push_back(
          {"VaArg __c2tc_empty_va = VaArg::from_int(0);", "__c2tc_empty_va"});
      bindings.push_back({"Slice<VaArg> __c2tc_va_view = "
                          "c2tc_va_pack_slice(&_Const __c2tc_va_pack, "
                          "&_Const __c2tc_empty_va);", {}});
    }
  }
  // A rule can reuse its input. The wrapper owns each by-value parameter
  // until cleanup when the body does not consume each one directly.
  const bool direct =
      use.rule->canCallDirectly(proto.getNumParams(), proto.isVariadic());
  auto value = ConvertIRFragment(use.rule->body, args, !direct);
  if (!value)
    return value.takeError();
  *value = WrapRuleBindings(std::move(*value), bindings);
  *value =
      ConvertRuleResult(std::move(*value), proto.getReturnType(), *use.rule);
  auto result = GetUnboxedTypeAsString(proto.getReturnType());
  auto body =
      proto.getReturnType()->isVoidType()
          ? *value + ";"
          : result + " __c2tc_result = " + *value + "; return __c2tc_result;";
  support_.AddRuleFunctionWrapper(
      name, llvm::formatv("__attribute__((weak)) _Safe {0} {1}({2}) {{ {3} }\n",
                          result, name,
                          parameters.empty() ? "void" : parameters, body)
                .str());
  return name;
}
} // namespace cpp2rust::converter2::emit
