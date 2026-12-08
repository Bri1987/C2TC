#include "protocols/types.h"

#include <cctype>

namespace cpp2rust::protocols {
namespace {

std::string StripSpaces(std::string text) {
  std::string result;
  result.reserve(text.size());
  for (char c : text)
    if (!std::isspace(static_cast<unsigned char>(c)))
      result.push_back(c);
  return result;
}

} // namespace

std::string NormalizeTypeName(clang::QualType type) {
  return StripSpaces(type.getAsString());
}

const std::vector<HandleTypeEntry> &BuiltinHandleTypes() {
  static const std::vector<HandleTypeEntry> entries = {
      {"FILE *", "CFile", "raw"},
      {"DIR *", "CDir", "raw_dir()", "CDir::adopt"},
  };
  return entries;
}

HandleRegistry::HandleRegistry(const std::vector<HandleTypeEntry> &entries)
    : entries_(BuiltinHandleTypes()) {
  entries_.insert(entries_.end(), entries.begin(), entries.end());
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    index_[StripSpaces(entries_[i].source_type)] = i;
  }
}

const HandleTypeEntry *HandleRegistry::Find(clang::QualType type) const {
  auto found = index_.find(NormalizeTypeName(type));
  return found == index_.end() ? nullptr : &entries_[found->second];
}

} // namespace cpp2rust::protocols
