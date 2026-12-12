#include "generator/record.h"
#include <iostream>

// 对应 record.rs::search_fields 的任意偏移顺序；直接运行生成模块，不依赖 C AST。
int main() {
  using cpp2rust::macros::Field;
  std::vector<Field> fields;
  const unsigned offsets[] = {16, 0, 12, 4, 8};
  for (unsigned i = 0; i != 5; ++i) {
    auto name = "f" + std::to_string(i);
    fields.push_back({name, offsets[i], 4, "Value"});
  }
  std::cout << "#include \"libc2tc.th\"\n#include \"libc2tc_macros.th\"\n"
            << cpp2rust::macros::EmitFields(
                   "Reordered", fields, cpp2rust::macros::NeedsFieldSearch(fields)) << R"(
_Owned struct Reordered { _Public: int f0, f1, f2, f3, f4; ~Reordered(Reordered this) {} };
C2TC_DEFINE_RECORD((Reordered), 20, __c2tc_Reordered_fields_search)
_Owned struct EmptyRecord { _Public: ~EmptyRecord(EmptyRecord this) {} };
C2TC_DEFINE_RECORD((EmptyRecord), 1, C2TC_NO_FIELDS)
typedef _Safe AnyPtr (*FieldCallback)(AnyPtr);
struct FieldOwner { int value; FieldCallback callback; };
_Safe AnyPtr field_identity(AnyPtr value) { return value; }
_Safe Value<struct FieldOwner> field_owner(
        const Value<struct FieldOwner> *_Borrow owner, int *_Borrow order) {
    *order = *order * 10 + 2;
    return owner->clone();
}
_Safe int field_rhs(const Value<struct FieldOwner> *_Borrow owner, int *_Borrow order) {
    *order = *order * 10 + 1;
    RefImmut<struct FieldOwner> guard = owner->deref()->borrow_immut();
    int value = guard.deref()->value + 3;
    c2tc_discard<RefImmut<struct FieldOwner>>(guard);
    return value;
}
_Safe int assign_value_fields(void) {
    Value<struct FieldOwner> owner = Rc<RefCell<struct FieldOwner>>::new(RefCell<struct FieldOwner>::new(
        (struct FieldOwner){.value = 4, .callback = nullptr}));
    Weak<RefCell<struct FieldOwner>> weak = Weak<RefCell<struct FieldOwner>>::new(&_Const owner);
    int order = 0;
    C2TC_WRITE_VALUE_FIELD_OWNED(field_owner(&_Const owner, &_Mut order), value,
                           field_rhs(&_Const owner, &_Mut order));
    C2TC_WRITE_VALUE_FIELD_OWNED(owner.clone(), callback, field_identity);
    if (order != 12 || C2TC_READ_VALUE_FIELD(owner, value) != 7) return 1;
    {
        RefImmut<struct FieldOwner> guard = owner.deref()->borrow_immut();
        FieldCallback callback = guard.deref()->callback;
        c2tc_discard<AnyPtr>(callback(c2tc_any_null()));
    }
    C2TC_WRITE_VALUE_FIELD_OWNED(owner.clone(), callback, nullptr);
    c2tc_discard<Value<struct FieldOwner>>(owner);
    Option<Value<struct FieldOwner>> remaining = weak.upgrade();
    int live = remaining.is_some();
    c2tc_discard<Option<Value<struct FieldOwner>>>(remaining);
    return live;
}
_Owned struct OwnedFieldOwner { _Public: Value<int> value; };
_Safe Value<int> owned_field_rhs(const Value<OwnedFieldOwner> *_Borrow owner) {
    RefImmut<OwnedFieldOwner> guard = owner->deref()->borrow_immut();
    int value = c2tc_value_read<int>(&_Const guard.deref()->value) + 1;
    c2tc_discard<RefImmut<OwnedFieldOwner>>(guard);
    Value<int> next = Rc<RefCell<int>>::new(RefCell<int>::new(value));
    return next;
}
_Safe int replace_owned_fields(void) {
    Value<int> first = Rc<RefCell<int>>::new(RefCell<int>::new(5));
    Weak<RefCell<int>> old = Weak<RefCell<int>>::new(&_Const first);
    Value<OwnedFieldOwner> owner = Rc<RefCell<OwnedFieldOwner>>::new(RefCell<OwnedFieldOwner>::new(
        (OwnedFieldOwner){.value = first}));
    Weak<RefCell<OwnedFieldOwner>> weak =
        Weak<RefCell<OwnedFieldOwner>>::new(&_Const owner);
    C2TC_REPLACE_VALUE_FIELD(owner, value, owned_field_rhs(&_Const owner));
    Option<Value<int>> remaining = old.upgrade();
    if (remaining.is_some()) return 9;
    c2tc_discard<Option<Value<int>>>(remaining);
    {
        RefImmut<OwnedFieldOwner> guard = owner.deref()->borrow_immut();
        if (c2tc_value_read<int>(&_Const guard.deref()->value) != 6) return 10;
    }
    Value<int> replacement = Rc<RefCell<int>>::new(RefCell<int>::new(8));
    C2TC_REPLACE_VALUE_FIELD(owner, value, replacement);
    c2tc_discard<Value<OwnedFieldOwner>>(owner);
    Option<Value<OwnedFieldOwner>> live = weak.upgrade();
    int leaked = live.is_some();
    c2tc_discard<Option<Value<OwnedFieldOwner>>>(live);
    return leaked;
}
_Safe int main(void) {
    Reordered value = { .f0 = 10, .f1 = 20, .f2 = 30, .f3 = 40, .f4 = 50 };
    int expected[5] = {20, 40, 50, 30, 10};
    _Unsafe {
        for (size_t i = 0; i != 5; ++i) {
            const int *p = (const int *)value.locate(i * 4, c2tc_field_type_token<int>);
            if (p == NULL || *p != expected[i]) return 1;
            int *q = (int *)value.locate_mut(i * 4, c2tc_field_type_token<int>);
            if (q == NULL || q != p) return 2;
            *q += 1;
            if (*p != expected[i] + 1 || value.len_at(i * 4) != SIZE_MAX) return 3;
        }
        if (value.locate(0, c2tc_field_type_token<Reordered>) != &value) return 4;
        if (value.locate(0, c2tc_field_type_token<float>) != NULL) return 5;
        if (value.locate(20, c2tc_field_type_token<int>) != NULL) return 6;
        EmptyRecord empty = {};
        if (empty.locate(0, c2tc_field_type_token<EmptyRecord>) != &empty) return 7;
        if (empty.locate(0, c2tc_field_type_token<int>) != NULL) return 8;
    }
    return assign_value_fields() || replace_owned_fields();
}
)";
}
