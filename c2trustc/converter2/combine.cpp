#include "converter2/combine.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/RecordLayout.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/Support/FormatVariadic.h>
#include <llvm/Support/SaveAndRestore.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "converter2/ast_helpers.h"
#include "converter2/source.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2 {
namespace {

std::string TagKey(const clang::TagDecl &decl) {
  if (decl.getIdentifier())
    return decl.getKindName().str() + "_tag_" + decl.getName().str();
  if (const auto *alias = decl.getTypedefNameForAnonDecl())
    return decl.getKindName().str() + "_alias_" + alias->getName().str();
  return {};
}

bool IsInUnit(const clang::SourceManager &sm, clang::SourceLocation loc,
              clang::FileID input) {
  if (loc.isInvalid() || sm.isInSystemHeader(loc))
    return false;
  for (auto file = sm.getFileID(sm.getExpansionLoc(loc)); file.isValid();) {
    if (file == input)
      return true;
    loc = sm.getIncludeLoc(file);
    if (loc.isInvalid())
      break;
    file = sm.getFileID(sm.getExpansionLoc(loc));
  }
  return false;
}

// Only types reachable from a C external declaration need common identity.
// The spelling of a typedef and the address of an AST node have no ABI role.
class InterfaceBuilder : public clang::RecursiveASTVisitor<InterfaceBuilder> {
public:
  InterfaceBuilder(const clang::ASTContext &ctx, clang::FileID input)
      : ctx_(ctx), input_(input) {}

  UnitInterface Run() {
    TraverseDecl(ctx_.getTranslationUnitDecl());
    for (auto *decl : ctx_.getTranslationUnitDecl()->decls()) {
      auto *value = clang::dyn_cast<clang::ValueDecl>(decl);
      if (!value || !value->getIdentifier() || value->isImplicit() ||
          !clang::isa<clang::VarDecl, clang::FunctionDecl>(value) ||
          !value->hasExternalFormalLinkage() ||
          !IsInUnit(ctx_.getSourceManager(), value->getLocation(), input_))
        continue;
      if (auto *fn = clang::dyn_cast<clang::FunctionDecl>(value);
          fn && fn->isMain() && fn->doesThisDeclarationHaveABody())
        interface_.defines_main = true;
      auto source_type = value->getType();
      // C permits an incomplete array declaration of a complete external
      // object. The combined AST checks any conflicting known extents.
      auto *array = ctx_.getAsArrayType(source_type);
      auto type = array ? "array(" + Describe(array->getElementType()) + ")"
                        : Describe(source_type);
      interface_.symbols.insert_or_assign(value->getName().str(),
                                          std::move(type));
    }
    return std::move(interface_);
  }

  bool TraverseDecl(clang::Decl *decl) {
    if (!decl || decl->isImplicit() ||
        ctx_.getSourceManager().isInSystemHeader(decl->getLocation()))
      return true;
    return clang::RecursiveASTVisitor<InterfaceBuilder>::TraverseDecl(decl);
  }

  bool VisitNamedDecl(clang::NamedDecl *decl) {
    if (decl->getIdentifier() &&
        IsInUnit(ctx_.getSourceManager(), decl->getLocation(), input_))
      interface_.identifiers.insert(decl->getNameAsString());
    return true;
  }

  bool VisitTypedefNameDecl(clang::TypedefNameDecl *decl) {
    if (!decl->getDeclContext()->isTranslationUnit() ||
        !IsInUnit(ctx_.getSourceManager(), decl->getLocation(), input_))
      return true;
    const auto type = decl->getUnderlyingType().getCanonicalType();
    std::string schema = "other";
    if (type->isBuiltinType())
      schema = "builtin:" + type.getAsString();
    else if (!type.hasQualifiers())
      if (const auto *tag = type->getAsTagDecl())
        schema = "tag:" + TagKey(*tag);
    interface_.aliases.emplace(decl->getNameAsString(), std::move(schema));
    return true;
  }

private:
  std::string Describe(clang::QualType type) {
    type = type.getCanonicalType();
    auto qualifiers = type.getLocalQualifiers().getAsString();
    if (const auto *pointer = type->getAs<clang::PointerType>())
      return qualifiers + "*(" + Describe(pointer->getPointeeType()) + ")";
    if (const auto *array = ctx_.getAsArrayType(type)) {
      std::string count;
      if (const auto *fixed = clang::dyn_cast<clang::ConstantArrayType>(array))
        count = std::to_string(fixed->getSize().getLimitedValue());
      return qualifiers + "[" + count + "](" +
             Describe(array->getElementType()) + ")";
    }
    if (const auto *fn = type->getAs<clang::FunctionType>()) {
      auto signature = Describe(fn->getReturnType()) + "(";
      if (const auto *proto = clang::dyn_cast<clang::FunctionProtoType>(fn)) {
        for (auto parameter : proto->param_types())
          signature += Describe(parameter) + ",";
        if (proto->isVariadic())
          signature += "...";
      }
      return signature + ")";
    }
    if (const auto *tag = type->getAsTagDecl();
        tag && IsInUnit(ctx_.getSourceManager(), tag->getLocation(), input_)) {
      auto key = TagKey(*tag);
      if (key.empty())
        return qualifiers + "anonymous(" + DescribeTag(*tag) + ")";
      auto [it, inserted] = interface_.tags.try_emplace(key);
      if (inserted)
        it->second = DescribeTag(*tag);
      const auto &sm = ctx_.getSourceManager();
      const auto file = sm.getFileID(
          sm.getExpansionLoc(tag->getCanonicalDecl()->getLocation()));
      if (file != input_)
        if (auto entry = sm.getFileEntryRefForID(file)) {
          llvm::SmallString<256> path(entry->getName());
          sm.getFileManager().makeAbsolutePath(path);
          interface_.tag_headers[key].insert(
              std::filesystem::path(path.str().str())
                  .lexically_normal()
                  .string());
        }
      return qualifiers + "tag(" + key + ")";
    }
    return type.getAsString();
  }

  std::string DescribeTag(const clang::TagDecl &tag) {
    if (const auto *record = clang::dyn_cast<clang::RecordDecl>(&tag)) {
      const auto *definition = record->getDefinition();
      if (!definition)
        return {};
      const auto &layout = ctx_.getASTRecordLayout(definition);
      auto schema = llvm::formatv("{0} {1} {2}", tag.getKindName().str(),
                                  layout.getSize().getQuantity(),
                                  layout.getAlignment().getQuantity())
                        .str();
      for (auto *field : definition->fields())
        schema += llvm::formatv(
                      ";{0}:{1}:{2}:{3}", field->getNameAsString(),
                      Describe(field->getType()),
                      layout.getFieldOffset(field->getFieldIndex()),
                      field->isBitField() ? llvm_compat::BitWidth(*field) : 0)
                      .str();
      return schema;
    }
    const auto *definition =
        clang::cast<clang::EnumDecl>(&tag)->getDefinition();
    if (!definition)
      return {};
    auto schema = Describe(definition->getIntegerType());
    for (auto *item : definition->enumerators()) {
      llvm::SmallString<32> value;
      item->getInitVal().toString(value);
      schema += ";" + item->getNameAsString() + "=" + value.str().str();
    }
    return schema;
  }

  const clang::ASTContext &ctx_;
  clang::FileID input_;
  UnitInterface interface_;
};

class UnitSpelling : public clang::RecursiveASTVisitor<UnitSpelling> {
public:
  UnitSpelling(const clang::ASTContext &ctx, clang::FileID input,
               const Source &source, const UnitComposition &composition,
               unsigned unit, std::vector<IncludeBoundary> *includes,
               std::vector<DeclarationSpan> *declarations,
               std::vector<SourceLine> *lines)
      : ctx_(ctx), input_(input), source_(source), composition_(composition),
        unit_(unit), includes_(includes), declarations_(declarations),
        lines_(lines) {
    if (includes) {
      std::vector<std::string> stack(1);
      for (auto &event : *includes) {
        if (event.path.empty()) {
          stack.pop_back();
        } else {
          // Implementation and include-only builds of a .c file have
          // separate internal linkage and can enable different macro branches.
          event.inline_in_unit =
              std::filesystem::path(event.path).extension() == ".c";
          // An inlined implementation inherits the scope of its containing
          // output file. A shared header must not acquire TU-specific names.
          stack.push_back(event.inline_in_unit ? stack.back() : event.path);
        }
        origins_[event.offset] = stack.back();
      }
    }
  }

  llvm::Expected<std::string> Run() {
    if (declarations_)
      for (const auto *decl : ctx_.getTranslationUnitDecl()->decls())
        if (!decl->isImplicit() && InInput(decl->getBeginLoc()))
          ++declarations_at_[decl->getBeginLoc()];
    for (auto *decl : ctx_.getTranslationUnitDecl()->decls()) {
      if (decl->isImplicit() || !InInput(decl->getLocation()))
        continue;
      if (includes_)
        MarkInlineIncludes(decl->getSourceRange());
      if (declarations_) {
        if (const auto *var = clang::dyn_cast<clang::VarDecl>(decl);
            var && var->hasInit() && var->hasExternalFormalLinkage() &&
            !Header(*var).empty() &&
            !DescribeDeclaration(*var, DeclarationSpan::UnitDefinition))
          return std::move(error_);
        if (const auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl);
            fn && !DescribeFunction(*fn))
          return std::move(error_);
      }
      if (!TraverseDecl(decl))
        return std::move(error_);
    }
    llvm::stable_sort(edits_, [](const auto &a, const auto &b) {
      return std::tuple(a.begin, -int64_t(a.end)) <
             std::tuple(b.begin, -int64_t(b.end));
    });
    std::vector<SourceEdit> edits;
    unsigned removed_until = 0;
    for (auto &entry : edits_) {
      if (entry.begin < removed_until)
        continue;
      if (entry.replaces_definition)
        removed_until = entry.end;
      edits.push_back(std::move(entry.edit));
    }
    if (declarations_)
      std::ranges::sort(*declarations_, {}, &DeclarationSpan::begin);
    return source_.Apply(input_, edits, includes_, declarations_, lines_);
  }

  // A fragment inside a declaration can depend on its scope or initialize
  // part of an array. Keep each occurrence in its containing file.
  void MarkInlineIncludes(clang::SourceRange range) {
    if (!InInput(range.getBegin()) || !InInput(range.getEnd()))
      return;
    const auto &sm = ctx_.getSourceManager();
    const auto begin = sm.getFileOffset(sm.getExpansionLoc(range.getBegin()));
    const auto end = sm.getFileOffset(sm.getExpansionLoc(range.getEnd()));
    auto entry = std::ranges::lower_bound(*includes_, begin, {},
                                          &IncludeBoundary::offset);
    for (; entry != includes_->end() && entry->offset <= end; ++entry)
      if (!entry->path.empty())
        entry->inline_in_unit = true;
  }

  bool TraverseFunctionDecl(clang::FunctionDecl *decl) {
    const auto *body =
        decl->doesThisDeclarationHaveABody()
            ? clang::dyn_cast<clang::CompoundStmt>(decl->getBody())
            : nullptr;
    auto function = body ? Replacement(*decl) : std::string();
    if (function.empty())
      return clang::RecursiveASTVisitor<UnitSpelling>::TraverseFunctionDecl(
          decl);
    FunctionConstants constants{std::move(function), {}, {}};
    llvm::SaveAndRestore guard(function_constants_, &constants);
    if (!clang::RecursiveASTVisitor<UnitSpelling>::TraverseFunctionDecl(decl))
      return false;
    if (constants.declarations.empty())
      return true;
    auto insertion = clang::Lexer::getLocForEndOfToken(
        body->getLBracLoc(), 0, ctx_.getSourceManager(), ctx_.getLangOpts());
    return Add(clang::CharSourceRange::getCharRange(insertion, insertion),
               "\n" + constants.declarations);
  }

  bool VisitPredefinedExpr(clang::PredefinedExpr *expr) {
    if (!function_constants_ || !InInput(expr->getLocation()) ||
        !expr->getFunctionName())
      return true;
    auto &constants = *function_constants_;
    const auto kind = static_cast<unsigned>(expr->getIdentKind());
    auto [name, inserted] = constants.names.try_emplace(kind);
    if (inserted) {
      name->second = composition_.PredefinedName(constants.function, kind);
      llvm::raw_string_ostream out(constants.declarations);
      out << "static const char " << name->second << "[] = ";
      expr->getFunctionName()->outputString(out);
      out << ";\n";
    }
    return Add(clang::CharSourceRange::getTokenRange(expr->getSourceRange()),
               name->second);
  }

  bool VisitNamedDecl(clang::NamedDecl *decl) {
    return clang::isa<clang::TagDecl>(decl) ||
           Rename(decl, decl->getLocation());
  }

  bool VisitDeclRefExpr(clang::DeclRefExpr *expr) {
    return Rename(expr->getDecl(), expr->getLocation());
  }

  bool VisitUnaryExprOrTypeTraitExpr(clang::UnaryExprOrTypeTraitExpr *expr) {
    // A type location does not visit the fields of a record defined inside
    // sizeof. Their widths and array bounds can refer to TU-local names.
    if (!expr->isArgumentType())
      return true;
    auto *record = expr->getArgumentType()->getAsRecordDecl();
    if (!record || !record->isCompleteDefinition() ||
        !expr->getSourceRange().fullyContains(record->getSourceRange()))
      return true;
    return TraverseDecl(record);
  }

  bool VisitTypedefTypeLoc(clang::TypedefTypeLoc loc) {
    return Rename(loc.getTypePtr()->getDecl(), loc.getNameLoc());
  }

  bool VisitRecordTypeLoc(clang::RecordTypeLoc loc) {
    return Rename(loc.getDecl(), loc.getNameLoc());
  }

  bool VisitEnumTypeLoc(clang::EnumTypeLoc loc) {
    return Rename(loc.getDecl(), loc.getNameLoc());
  }

  bool VisitTagDecl(clang::TagDecl *decl) {
    auto key = TagKey(*decl);
    if (!decl->getDeclContext()->isTranslationUnit() || key.empty())
      return true;
    const bool shared = composition_.IsShared(key, unit_, Header(*decl));
    const auto name = composition_.TagName(key, unit_, Header(*decl));
    if (!Rename(decl, decl->getLocation()))
      return false;
    if (!decl->isCompleteDefinition())
      return true;
    const auto braces = decl->getBraceRange();
    auto tag = [&] {
      // C permits "struct{" with no space before the opening brace.
      const auto &sm = ctx_.getSourceManager();
      auto before = braces.getBegin().getLocWithOffset(-1);
      auto c = static_cast<unsigned char>(*sm.getCharacterData(before));
      return (std::isspace(c) ? "" : " ") + name + " ";
    };
    // In file mode the shared header itself is deduplicated before analysis.
    if (!includes_ && shared && !composition_.OwnsDefinition(key, unit_))
      return Add(clang::CharSourceRange::getTokenRange(braces),
                 decl->getIdentifier() ? "" : tag(), true);
    if (shared && !decl->getIdentifier())
      return Add(clang::CharSourceRange::getCharRange(braces.getBegin(),
                                                      braces.getBegin()),
                 tag());
    if (shared && declarations_ && clang::isa<clang::RecordDecl>(decl))
      return DescribeDeclaration(*decl, DeclarationSpan::SharedRecord, name);
    return true;
  }

private:
  // Only split complete single-declarator statements at a file boundary.
  bool DescribeDeclaration(const clang::Decl &decl, DeclarationSpan::Kind kind,
                           std::string signature = {},
                           bool default_visibility = false) {
    if (declarations_at_.lookup(decl.getBeginLoc()) != 1)
      return true;
    auto last = decl.getEndLoc();
    const auto *fn = clang::dyn_cast<clang::FunctionDecl>(&decl);
    if (!fn || !fn->doesThisDeclarationHaveABody()) {
      auto semicolon = clang::Lexer::findNextToken(
          last, ctx_.getSourceManager(), ctx_.getLangOpts());
      if (!semicolon || semicolon->isNot(clang::tok::semi))
        return true;
      last = semicolon->getLocation();
    }
    auto located = source_.Locate(clang::CharSourceRange::getTokenRange(
        decl.getBeginLoc(), last));
    if (!located) {
      error_ = located.takeError();
      return false;
    }
    const unsigned begin = located->bytes.getOffset();
    const unsigned end = begin + located->bytes.getLength();
    auto boundary = std::ranges::upper_bound(*includes_, begin, {},
                                             &IncludeBoundary::offset);
    if (boundary != includes_->end() && boundary->offset < end)
      return true;
    declarations_->push_back({.begin = begin,
                              .end = end,
                              .signature = std::move(signature),
                              .default_visibility = default_visibility,
                              .kind = kind});
    return true;
  }

  bool DescribeFunction(const clang::FunctionDecl &fn) {
    if (Header(fn).empty() || !fn.hasPrototype() || fn.isInlined() ||
        !fn.hasExternalFormalLinkage())
      return true;
    if (fn.doesThisDeclarationHaveABody())
      return DescribeDeclaration(fn, DeclarationSpan::UnitDefinition);
    if (!llvm::all_of(
            fn.attrs(),
            [](const auto *attribute) {
              return IsSourceOnlyFunctionAttribute(attribute) ||
                     clang::isa<clang::DeprecatedAttr, clang::VisibilityAttr,
                                clang::WarnUnusedResultAttr>(attribute);
            }) ||
        !llvm::none_of(fn.parameters(), [](const auto *parameter) {
          return parameter->hasAttrs();
        }))
      return true;

    std::string signature = fn.getNameAsString() + ":" +
                            fn.getType().getCanonicalType().getAsString();
    bool default_visibility = false;
    if (const auto *attribute = fn.getAttr<clang::VisibilityAttr>()) {
      default_visibility =
          attribute->getVisibility() == clang::VisibilityAttr::Default;
      if (!default_visibility)
        signature += ":" + std::to_string(attribute->getVisibility());
    }
    return DescribeDeclaration(fn, DeclarationSpan::Prototype,
                               std::move(signature), default_visibility);
  }

  bool InInput(clang::SourceLocation loc) const {
    const auto &sm = ctx_.getSourceManager();
    return loc.isValid() && sm.getFileID(sm.getExpansionLoc(loc)) == input_;
  }

  llvm::StringRef Header(const clang::NamedDecl &decl) const {
    auto at = origins_.upper_bound(
        ctx_.getSourceManager().getFileOffset(decl.getLocation()));
    return at == origins_.begin() ? llvm::StringRef()
                                  : llvm::StringRef(std::prev(at)->second);
  }

  std::string Replacement(const clang::NamedDecl &decl) const {
    if (!decl.getIdentifier())
      return {};
    auto name = decl.getName().str();
    auto header = Header(decl);
    if (const auto *tag = clang::dyn_cast<clang::TagDecl>(&decl)) {
      auto key = TagKey(*tag);
      return tag->getDeclContext()->isTranslationUnit()
                 ? composition_.TagName(key, unit_, header)
                 : "";
    }
    if (const auto *item = clang::dyn_cast<clang::EnumConstantDecl>(&decl)) {
      const auto *tag = clang::cast<clang::EnumDecl>(item->getDeclContext());
      if (!tag->getDeclContext()->isTranslationUnit())
        return {};
      auto key = TagKey(*tag);
      return composition_.EnumeratorName(key, name, unit_, header);
    }
    if (clang::isa<clang::TypedefNameDecl>(decl))
      return decl.getDeclContext()->isTranslationUnit()
                 ? composition_.AliasName(name, unit_, header)
                 : "";
    if (llvm_compat::HasInternalLinkage(decl) &&
        clang::isa<clang::FunctionDecl, clang::VarDecl>(decl))
      return composition_.LocalName(unit_, name, header);
    return {};
  }

  bool Rename(const clang::NamedDecl *decl, clang::SourceLocation loc) {
    if (!InInput(loc) || !InInput(decl->getCanonicalDecl()->getLocation()))
      return true;
    // C allows identical typedefs in distinct headers. Use the written
    // alias so its generated name does not depend on include order.
    const auto *target = clang::isa<clang::TypedefNameDecl>(decl)
                             ? decl
                             : clang::cast<clang::NamedDecl>(decl->getCanonicalDecl());
    auto text = Replacement(*target);
    if (text.empty() || !renamed_.insert(loc).second)
      return true;
    return Add(clang::CharSourceRange::getTokenRange(loc), std::move(text));
  }

  bool Add(clang::CharSourceRange range, std::string text,
           bool replaces_definition = false) {
    auto located = source_.Locate(range);
    if (!located) {
      error_ = located.takeError();
      return false;
    }
    const auto bytes = located->bytes;
    edits_.push_back({{range, std::move(text)},
                      bytes.getOffset(),
                      bytes.getOffset() + bytes.getLength(),
                      replaces_definition});
    return true;
  }

  struct Entry {
    SourceEdit edit;
    unsigned begin;
    unsigned end;
    bool replaces_definition;
  };
  struct FunctionConstants {
    std::string function;
    std::map<unsigned, std::string> names;
    std::string declarations;
  };
  FunctionConstants *function_constants_ = nullptr;
  const clang::ASTContext &ctx_;
  clang::FileID input_;
  const Source &source_;
  const UnitComposition &composition_;
  unsigned unit_;
  std::vector<IncludeBoundary> *includes_;
  std::vector<DeclarationSpan> *declarations_;
  std::vector<SourceLine> *lines_;
  llvm::DenseMap<clang::SourceLocation, unsigned> declarations_at_;
  std::map<unsigned, std::string> origins_;
  llvm::DenseSet<clang::SourceLocation> renamed_;
  std::vector<Entry> edits_;
  llvm::Error error_ = llvm::Error::success();
};

} // namespace

UnitInterface DescribeUnit(const clang::ASTContext &ctx, clang::FileID input) {
  return InterfaceBuilder(ctx, input).Run();
}

UnitComposition::UnitComposition(const std::vector<std::string> &files) {
  std::set<std::string> used;
  for (const auto &file : files) {
    auto base = IdentifierStem(std::filesystem::path(file).stem().string());
    std::ranges::transform(base, base.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    auto name = base;
    for (unsigned i = 2; used.contains(name); ++i)
      name = base + '_' + std::to_string(i);
    used.insert(name);
    unit_names_.push_back(std::move(name));
  }
}

llvm::Error UnitComposition::Add(unsigned unit,
                                 const UnitInterface &interface) {
  for (const auto &name : interface.identifiers)
    names_.Reserve(name);
  for (const auto &[name, schema] : interface.aliases)
    aliases_[name].insert(schema);
  for (const auto &[name, type] : interface.symbols) {
    auto [it, inserted] = symbols_.try_emplace(name, type);
    if (!inserted && it->second != type)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "incompatible declarations of '%s' across inputs", name.c_str());
  }
  for (const auto &[name, schema] : interface.tags) {
    auto [it, inserted] =
        tags_.try_emplace(name, Definition{unit, schema, {}, {}});
    it->second.users.insert(unit);
    if (auto headers = interface.tag_headers.find(name);
        headers != interface.tag_headers.end())
      it->second.headers.insert(headers->second.begin(), headers->second.end());
    if (inserted || schema.empty())
      continue;
    if (it->second.schema.empty()) {
      it->second.unit = unit;
      it->second.schema = schema;
    } else if (it->second.schema != schema)
      return llvm::createStringError(
          llvm::inconvertibleErrorCode(),
          "incompatible definitions of '%s' across inputs", name.c_str());
  }
  return llvm::Error::success();
}

namespace {
std::string TagSpelling(llvm::StringRef key) {
  if (auto split = key.find("_tag_"); split != llvm::StringRef::npos)
    return key.drop_front(split + 5).str();
  return key.drop_front(key.find("_alias_") + 7).str();
}
} // namespace

void UnitComposition::PrepareNames() {
  std::set<std::string> assigned;
  for (const auto &[key, definition] : tags_) {
    auto name = TagSpelling(key);
    const auto aliases = aliases_.find(name);
    const bool conflict =
        symbols_.contains(name) || assigned.contains(name) ||
        (aliases != aliases_.end() &&
         aliases->second != std::set<std::string>{"tag:" + key});
    if (conflict)
      name = names_.Allocate("shared-tag:" + key,
                             name + '_' + key.substr(0, key.find('_')));
    assigned.insert(name);
    tag_names_.emplace(key, std::move(name));
  }
}

std::string UnitComposition::LocalName(unsigned unit, llvm::StringRef name,
                                       llvm::StringRef header) const {
  const auto scope = header.empty() ? "local:" + std::to_string(unit)
                                    : "header:" + header.str();
  auto prefix =
      header.empty()
          ? (unit < unit_names_.size() ? unit_names_[unit]
                                       : "source_" + std::to_string(unit))
          : IdentifierStem(std::filesystem::path(header.str()).stem().string());
  const auto identity = scope + ':' + name.str();
  prefix += '_';
  name.consume_front_insensitive(prefix);
  return names_.Allocate(identity, prefix + name.str());
}

std::string UnitComposition::TagName(llvm::StringRef key, unsigned unit,
                                     llvm::StringRef header) const {
  if (IsShared(key, unit, header))
    return tag_names_.at(key.str());
  return LocalName(unit, TagSpelling(key), header);
}

std::string UnitComposition::AliasName(llvm::StringRef name, unsigned unit,
                                       llvm::StringRef header) const {
  const auto found = aliases_.find(name);
  if (!symbols_.contains(name) && found != aliases_.end() &&
      found->second.size() == 1) {
    const auto &schema = *found->second.begin();
    if (schema.starts_with("builtin:") ||
        (schema.starts_with("tag:") &&
         IsShared(schema.substr(4), unit, header)))
      return name.str();
  }
  return LocalName(unit, name, header);
}

std::string UnitComposition::PredefinedName(llvm::StringRef function,
                                            unsigned kind) const {
  return names_.Allocate(
      llvm::formatv("predefined:{0}:{1}", function.str(), kind).str(),
      "__c2tc_function_name");
}

std::string UnitComposition::EnumeratorName(llvm::StringRef key,
                                            llvm::StringRef name, unsigned unit,
                                            llvm::StringRef header) const {
  if (!IsShared(key, unit, header))
    return LocalName(unit, name, header);
  return names_.Allocate("enumerator:" + key.str() + ':' + name.str(),
                         TagName(key, unit) + '_' + name.str());
}

bool UnitComposition::IsShared(llvm::StringRef tag, unsigned unit,
                               llvm::StringRef header) const {
  auto it = tags_.find(std::string_view(tag));
  return it != tags_.end() &&
         (it->second.users.contains(unit) ||
          it->second.headers.contains(std::string_view(header)));
}

bool UnitComposition::OwnsDefinition(llvm::StringRef tag, unsigned unit) const {
  auto it = tags_.find(std::string_view(tag));
  return it != tags_.end() && it->second.unit == unit;
}

llvm::Expected<std::string>
ComposeUnit(const clang::ASTContext &ctx, clang::FileID input,
            const Source &source, const UnitComposition &composition,
            unsigned unit, std::vector<IncludeBoundary> *includes,
            std::vector<DeclarationSpan> *declarations,
            std::vector<SourceLine> *lines) {
  auto text = UnitSpelling(ctx, input, source, composition, unit, includes,
                           declarations, lines)
                  .Run();
  if (!text)
    return text.takeError();
  return source.IsolatePragmas(input, std::move(*text), includes, declarations,
                               lines);
}
} // namespace cpp2rust::converter2
