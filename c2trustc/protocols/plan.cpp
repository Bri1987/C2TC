#include "protocols/plan.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Type.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>

#include <array>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "protocols/types.h"

namespace cpp2rust::protocols {

// Select the checked stdio entry point by the native declaration.
std::optional<NativeFormat> FindNativeFormat(const clang::FunctionDecl &decl) {
  const auto &sm = decl.getASTContext().getSourceManager();
  const auto *definition = decl.getDefinition();
  if (!decl.getIdentifier() ||
      (definition && !sm.isInSystemHeader(definition->getLocation())) ||
      llvm::none_of(decl.redecls(), [&](const auto *redeclaration) {
        return sm.isInSystemHeader(redeclaration->getLocation());
      }))
    return std::nullopt;
  static constexpr std::pair<llvm::StringLiteral, NativeFormat> wrappers[] = {
      {"printf", {0, "safe_printf"}},
      {"fprintf", {1, "c2tc_native_fprintf_direct"}},
      {"snprintf", {2, "c2tc_native_snprintf"}},
      {"dprintf", {1, "c2tc_native_dprintf"}},
      {"err",
       {.format_index = 1,
        .wrapper = "c2tc_native_err",
        .null_format_exits = true}},
      {"sprintf", {1, "c2tc_native_sprintf"}},
      {"asprintf", {1, "c2tc_native_asprintf"}},
      {"vprintf", {0, "c2tc_vprintf", true}},
      {"vfprintf", {1, "c2tc_vfprintf", true}},
      {"vsprintf", {1, "c2tc_vsprintf", true}},
      {"vsnprintf", {2, "c2tc_vsnprintf", true}},
      {"vasprintf", {1, "c2tc_vasprintf", true}},
  };
  for (const auto &[symbol, format] : wrappers)
    if (decl.getName() == symbol &&
        decl.isVariadic() == !format.managed_cursor &&
        decl.getNumParams() == format.format_index + 1 + format.managed_cursor)
      return format;
  return std::nullopt;
}

namespace {

llvm::Error Invalid(llvm::StringRef origin, llvm::StringRef message) {
  return llvm::createStringError(
      std::make_error_code(std::errc::invalid_argument), "%s: %s",
      origin.str().c_str(), message.str().c_str());
}

llvm::Expected<Role> ParseRole(const llvm::json::Object &object,
                               llvm::StringRef origin, bool is_return) {
  auto kind = object.getString("kind");
  if (!kind)
    return Invalid(origin, "role needs a kind");
  auto parsed_kind = ParseKind(*kind);
  if (!parsed_kind)
    return Invalid(origin, "unknown role kind");

  Role role;
  role.kind = *parsed_kind;
  role.access = is_return ? Access::Return : Access::In;
  if (is_return) {
    if (auto access = object.getString("access")) {
      auto parsed = ParseAccess(*access);
      if (!parsed || *parsed != Access::Return)
        return Invalid(origin, "return role access must be return");
    }
  } else if (auto access = object.getString("access")) {
    auto parsed = ParseAccess(*access);
    if (!parsed)
      return Invalid(origin, "unknown access");
    role.access = *parsed;
  }
  if (auto ownership = object.getString("ownership")) {
    auto parsed = ParseOwnership(*ownership);
    if (!parsed)
      return Invalid(origin, "unknown ownership");
    role.ownership = *parsed;
  } else {
    role.ownership =
        role.kind == Kind::Scalar ? Ownership::None : Ownership::Borrowed;
  }
  if (auto length = object.getInteger("length_index")) {
    if (*length < 0)
      return Invalid(origin, "length_index must be >= 0");
    role.length_index = static_cast<unsigned>(*length);
  }
  if (auto fixed = object.getInteger("fixed_length")) {
    if (*fixed < 0)
      return Invalid(origin, "fixed_length must be >= 0");
    role.fixed_length = static_cast<unsigned>(*fixed);
  }
  if (auto tied = object.getInteger("tied_to")) {
    if (*tied < 0)
      return Invalid(origin, "tied_to must be >= 0");
    role.tied_to = static_cast<unsigned>(*tied);
  }
  if (auto context = object.getInteger("context_for")) {
    if (*context < 0)
      return Invalid(origin, "context_for must be >= 0");
    role.context_for = static_cast<unsigned>(*context);
  }
  if (auto deallocator = object.getString("deallocator"))
    role.deallocator = deallocator->str();
  if (auto optional = object.getBoolean("optional"))
    role.optional = *optional;
  if (const auto *condition = object.get("write_if")) {
    const auto *fields = condition->getAsObject();
    if (!fields)
      return Invalid(origin, "write_if must be an object");
    const auto op = fields->getString("op");
    const auto value = fields->getInteger("value");
    if (!op || !value ||
        (*op != "==" && *op != "!=" && *op != "<" && *op != "<=" &&
         *op != ">" && *op != ">="))
      return Invalid(origin,
                     "write_if needs a comparison op and integer value");
    role.write_if = WriteCondition{op->str(), *value};
  }
  return role;
}

llvm::Expected<std::optional<Binding>>
ParseBinding(const llvm::json::Value &value, llvm::StringRef origin) {
  const auto *object = value.getAsObject();
  if (!object)
    return Invalid(origin, "contract entry must be an object");
  auto symbol = object->getString("symbol");
  if (!symbol || symbol->empty())
    return Invalid(origin, "contract entry needs a symbol");

  if (object->get("protocol"))
    return Invalid(origin, "protocol names are not supported; use roles");

  Binding binding;
  binding.symbol = symbol->str();
  std::set<unsigned> seen_indices;
  if (const auto *params = object->getArray("params")) {
    for (const auto &item : *params) {
      const auto *param = item.getAsObject();
      if (!param)
        return Invalid(origin, "param entry must be an object");
      auto index = param->getInteger("index");
      if (!index || *index < 0)
        return Invalid(origin, "param entry needs a non-negative index");
      const unsigned param_index = static_cast<unsigned>(*index);
      if (!seen_indices.insert(param_index).second)
        return Invalid(origin, "duplicate param index");
      auto role = ParseRole(*param, origin, false);
      if (!role)
        return role.takeError();
      binding.params.push_back({param_index, std::move(*role)});
    }
  }
  if (const auto *ret = object->get("return")) {
    const auto *ret_object = ret->getAsObject();
    if (!ret_object)
      return Invalid(origin, "return must be an object");
    auto role = ParseRole(*ret_object, origin, true);
    if (!role)
      return role.takeError();
    binding.return_role = std::move(*role);
  }
  if (binding.params.empty() && !binding.return_role)
    return Invalid(origin, "contract entry needs params or return");
  return std::optional<Binding>(std::move(binding));
}

llvm::Expected<HandleTypeEntry> ParseHandleType(const llvm::json::Value &value,
                                                llvm::StringRef origin) {
  const auto *object = value.getAsObject();
  if (!object)
    return Invalid(origin, "handle type must be an object");
  auto type = object->getString("type");
  if (!type || type->empty())
    return Invalid(origin, "handle type needs a type");
  HandleTypeEntry entry;
  entry.source_type = type->str();
  if (auto representation = object->getString("representation"))
    entry.representation = representation->str();
  if (auto raw = object->getString("raw"))
    entry.raw_field = raw->str();
  if (auto adopt = object->getString("adopt"))
    entry.adopt = adopt->str();
  return entry;
}

} // namespace

llvm::Expected<ContractTable> ContractTable::LoadFile(llvm::StringRef path) {
  auto buffer = llvm::MemoryBuffer::getFile(path);
  if (!buffer) {
    return llvm::createStringError(buffer.getError(), "cannot read %s",
                                   path.str().c_str());
  }
  auto parsed = llvm::json::parse((*buffer)->getBuffer());
  if (!parsed)
    return parsed.takeError();
  const auto *root = parsed->getAsObject();
  if (!root)
    return llvm::createStringError(std::errc::invalid_argument,
                                   "contract root must be an object");
  ContractTable table;
  if (const auto *contracts = root->getArray("contracts")) {
    for (const auto &value : *contracts) {
      auto binding = ParseBinding(value, path);
      if (!binding)
        return binding.takeError();
      if (!table.index_.try_emplace((*binding)->symbol, table.entries_.size())
               .second)
        return llvm::createStringError(std::errc::invalid_argument,
                                       "duplicate contract symbol: %s",
                                       (*binding)->symbol.c_str());
      table.entries_.push_back(std::move(**binding));
    }
  }
  if (const auto *handles = root->getArray("handle_types")) {
    for (const auto &value : *handles) {
      auto entry = ParseHandleType(value, path);
      if (!entry)
        return entry.takeError();
      table.handle_types_.push_back(std::move(*entry));
    }
  }
  return table;
}

const Binding *ContractTable::Find(llvm::StringRef symbol) const {
  auto found = index_.find(symbol.str());
  return found == index_.end() ? nullptr : &entries_[found->second];
}

bool ContractTable::HasDeallocator(llvm::StringRef symbol) const {
  for (const Binding &binding : entries_) {
    for (const auto &param : binding.params)
      if (param.role.deallocator == symbol)
        return true;
    if (binding.return_role && binding.return_role->deallocator == symbol)
      return true;
  }
  return false;
}

llvm::StringRef DefaultContractPath() {
#ifdef RULES_SRC_DIR
  return RULES_SRC_DIR "/contracts/protocols.json";
#else
  return {};
#endif
}

llvm::Expected<ContractTable> ContractTable::LoadConfigured() {
  if (const char *path = std::getenv("CPP2RUST_PROTOCOL_CONTRACT");
      path && *path)
    return LoadFile(path);
  auto path = DefaultContractPath();
  if (!path.empty() && llvm::sys::fs::exists(path))
    return LoadFile(path);
  return ContractTable{};
}

namespace detail {
namespace {

Role CStringRole(Access access, Ownership ownership) {
  Role role;
  role.kind = Kind::CString;
  role.access = access;
  role.ownership = ownership;
  return role;
}

Role PointerRole(Access access, Ownership ownership) {
  Role role;
  role.kind = Kind::Pointer;
  role.access = access;
  role.ownership = ownership;
  return role;
}

Role BufferRole(unsigned length_index) {
  Role role;
  role.kind = Kind::Buffer;
  role.access = Access::In;
  role.ownership = Ownership::Borrowed;
  role.length_index = length_index;
  return role;
}

enum class Family {
  Strto,
  Ctime,
  Strnlen,
};

struct Entry {
  const char *name;
  Family family;
};

// 未命中 rules_trustc 时，为这些系统调用补充边界角色。
const Entry kBuiltins[] = {
    {"strtod", Family::Strto},    {"strtof", Family::Strto},
    {"strtold", Family::Strto},   {"strtol", Family::Strto},
    {"strtoll", Family::Strto},   {"strtoul", Family::Strto},
    {"strtoull", Family::Strto},  {"strtoimax", Family::Strto},
    {"strtoumax", Family::Strto}, {"ctime", Family::Ctime},
    {"strnlen", Family::Strnlen},
};

} // namespace

bool ApplyBuiltinRoles(const clang::FunctionDecl &decl,
                       const clang::FunctionProtoType &proto,
                       std::vector<std::optional<Role>> &params) {
  const std::string name = decl.getCanonicalDecl()->getNameAsString();
  const unsigned count = proto.getNumParams();

  for (const Entry &entry : kBuiltins) {
    if (name != entry.name)
      continue;
    switch (entry.family) {
    case Family::Strto: {
      if (count < 2 || count > 3)
        return false;
      params[0] = CStringRole(Access::In, Ownership::Borrowed);
      Role end = PointerRole(Access::Out, Ownership::Interior);
      end.tied_to = 0;
      end.optional = true;
      params[1] = end;
      return true;
    }
    case Family::Ctime:
      if (count != 1)
        return false;
      params[0] = PointerRole(Access::In, Ownership::Borrowed);
      return true;
    case Family::Strnlen:
      if (count != 2)
        return false;
      params[0] = BufferRole(1);
      return true;
    }
  }
  return false;
}
} // namespace detail

namespace {

struct PartialPlan {
  std::vector<std::optional<Role>> params;
  std::optional<Role> return_role;
  bool user_binding = false;
};

Role ScalarRole(Access access = Access::In) {
  Role role;
  role.kind = Kind::Scalar;
  role.access = access;
  role.ownership = Ownership::None;
  return role;
}

Role CStringRole(Access access, Ownership ownership) {
  Role role;
  role.kind = Kind::CString;
  role.access = access;
  role.ownership = ownership;
  return role;
}

bool IsCStringParam(clang::QualType type) {
  type = type.getUnqualifiedType();
  return type->isPointerType() && type->getPointeeType().isConstQualified() &&
         IsCChar(type->getPointeeType());
}

bool HasIntegerParam(const clang::FunctionProtoType &proto) {
  for (clang::QualType type : proto.param_types())
    if (type->isIntegerType())
      return true;
  return false;
}

bool AllPointerParamsAreConstCString(const clang::FunctionProtoType &proto) {
  bool saw_pointer = false;
  for (clang::QualType type : proto.param_types()) {
    if (!type->isPointerType())
      continue;
    saw_pointer = true;
    if (!IsCStringParam(type))
      return false;
  }
  return saw_pointer;
}

std::optional<Role> DefaultReturnRole(clang::QualType type) {
  type = type.getUnqualifiedType();
  if (type->isVoidType() || IsScalar(type))
    return ScalarRole(Access::Return);
  if (type->isPointerType() && IsCChar(type->getPointeeType()))
    return CStringRole(Access::Return, Ownership::Copy);
  return std::nullopt;
}

std::optional<Role> DefaultParamRole(const clang::FunctionProtoType &proto,
                                     unsigned index,
                                     const HandleRegistry &handles,
                                     bool cstring_allowed) {
  clang::QualType type = proto.getParamType(index).getUnqualifiedType();
  if (IsScalar(type))
    return ScalarRole();
  if (handles.Find(type) != nullptr) {
    Role role;
    role.kind = Kind::Handle;
    role.access = Access::In;
    role.ownership = Ownership::Borrowed;
    return role;
  }
  if (cstring_allowed && IsCStringParam(type))
    return CStringRole(Access::In, Ownership::Borrowed);
  return std::nullopt;
}

bool FillDefaults(const clang::FunctionProtoType &proto,
                  const HandleRegistry &handles, PartialPlan &plan,
                  std::string &error) {
  const unsigned count = proto.getNumParams();
  const bool cstring_allowed =
      AllPointerParamsAreConstCString(proto) && !HasIntegerParam(proto);
  for (unsigned i = 0; i < count; ++i) {
    if (plan.params[i])
      continue;
    plan.params[i] = DefaultParamRole(proto, i, handles, cstring_allowed);
    if (!plan.params[i]) {
      error = "parameter " + std::to_string(i) +
              " has no role and cannot be defaulted";
      return false;
    }
  }
  if (!plan.return_role)
    plan.return_role = DefaultReturnRole(proto.getReturnType());
  if (!plan.return_role) {
    error = "return type has no role and cannot be defaulted";
    return false;
  }
  return true;
}

} // namespace

bool HasBoundaryShape(const clang::FunctionProtoType &proto) {
  if (proto.isVariadic())
    return true;
  for (clang::QualType type : proto.param_types())
    if (type->isPointerType())
      return true;
  return proto.getReturnType()->isPointerType() ||
         proto.getReturnType()->isRecordType();
}

std::optional<BoundaryPlan> PlanBoundary(const clang::FunctionDecl &decl,
                                         const ContractTable &table,
                                         std::string &error) {
  error.clear();
  const auto *proto = decl.getType()->getAs<clang::FunctionProtoType>();
  if (!proto)
    return std::nullopt;
  if (proto->isVariadic())
    return std::nullopt;

  HandleRegistry handles(table.handle_types());
  PartialPlan plan;
  plan.params.resize(proto->getNumParams());

  const Binding *binding =
      table.Find(decl.getCanonicalDecl()->getNameAsString());
  if (binding) {
    plan.user_binding = true;
    for (const auto &param : binding->params) {
      if (param.index >= plan.params.size()) {
        error = "role index out of range";
        return std::nullopt;
      }
      plan.params[param.index] = param.role;
    }
    plan.return_role = binding->return_role;
  } else {
    detail::ApplyBuiltinRoles(decl, *proto, plan.params);
  }

  if (!FillDefaults(*proto, handles, plan, error)) {
    if (!plan.user_binding)
      error.clear();
    return std::nullopt;
  }

  FunctionRoles roles;
  for (unsigned i = 0; i < plan.params.size(); ++i)
    roles.params.push_back({i, *plan.params[i]});
  roles.return_role = *plan.return_role;

  if (!ValidateRoles(*proto, roles, error)) {
    if (!plan.user_binding)
      error.clear();
    return std::nullopt;
  }
  return BoundaryPlan{std::move(roles)};
}

} // namespace cpp2rust::protocols
