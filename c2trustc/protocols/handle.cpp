#include "protocols/handle.h"

namespace cpp2rust::protocols {

std::string HandleOps::BorrowRaw(const std::string &deref_expr) const {
  if (raw_field.empty())
    return {};
  return deref_expr + "->" + raw_field;
}

bool HandleOps::SupportsOwnedOut() const {
  return !representation.empty() && !adopt.empty();
}

std::optional<std::vector<std::string>>
HandleOps::OwnedValue(const std::string &raw_expr,
                      const std::string &result) const {
  if (!SupportsOwnedOut())
    return std::nullopt;
  const std::string value = result + "_value";
  const std::string adopt_expr = adopt == "aggregate"
                                     ? representation + " " + value + " = { ." +
                                           raw_field + " = " + raw_expr + " };"
                                     : representation + " " + value + " = " +
                                           adopt + "(" + raw_expr + ");";
  return std::vector<std::string>{
      "if (" + raw_expr + " != nullptr) { _Unsafe { " + adopt_expr + result +
      " = Ptr<" + representation + ">::alloc(" + value + "); } }"};
}

std::optional<HandleOps> FindHandleOps(const HandleRegistry &handles,
                                       clang::QualType type) {
  const HandleTypeEntry *entry = handles.Find(type);
  if (!entry || entry->representation.empty() || entry->raw_field.empty())
    return std::nullopt;
  return HandleOps{entry->representation, entry->source_type, entry->raw_field,
                   entry->adopt};
}

std::optional<HandleOps> FindHandleOutOps(const HandleRegistry &handles,
                                          clang::QualType type) {
  if (!type->isPointerType())
    return std::nullopt;
  clang::QualType pointee = type->getPointeeType();
  const HandleTypeEntry *entry = handles.Find(pointee);
  if (!entry)
    return std::nullopt;
  HandleOps ops{entry->representation, pointee.getAsString(), entry->raw_field,
                entry->adopt};
  if (!ops.SupportsOwnedOut())
    return std::nullopt;
  return ops;
}

} // namespace cpp2rust::protocols
