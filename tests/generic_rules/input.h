#pragma clang system_header
/* 定向测试通用规则 IR；字段名用作不同规则操作，不与 C 本身语义作等价断言。 */
typedef struct GenericRuleSource { int value, borrow, taken, taken_borrow; } GenericRuleSource;
int generic_rule_copy(int value);
int generic_rule_take(int value);
void generic_rule_set(GenericRuleSource *box, int value);
int generic_rule_method(GenericRuleSource *box, int value);
int generic_rule_read(GenericRuleSource *box);
GenericRuleSource generic_rule_owned(GenericRuleSource *box, int value);
int generic_rule_nested(GenericRuleSource *box, GenericRuleSource *other, int value);
int generic_rule_nested_void(GenericRuleSource *box, GenericRuleSource *other, int value);
void generic_rule_void(GenericRuleSource *box, int value);
GenericRuleSource generic_rule_owned_source(GenericRuleSource *box);
int generic_rule_effect(void);
int generic_rule_count(void);
int generic_rule_borrowed(GenericRuleSource box, int value);
int generic_rule_raw_const(int value);
int generic_rule_raw_mut(int value);
int generic_rule_short_and(GenericRuleSource *box, GenericRuleSource *other, int value);
int generic_rule_short_or(GenericRuleSource *box, GenericRuleSource *other, int value);
int generic_rule_conditional(GenericRuleSource *box, GenericRuleSource *other, int value);
int generic_rule_consume(GenericRuleSource box);
int generic_rule_block(int value);

typedef struct GenericRuleContainerSource { GenericRuleSource member; int modify; } GenericRuleContainerSource;
int generic_rule_factory_observe(GenericRuleSource box);
int generic_rule_factory_consume(GenericRuleSource box);
int generic_rule_factory_nested_observe(GenericRuleSource *box, GenericRuleSource other);
int generic_rule_factory_nested_consume(GenericRuleSource *box, GenericRuleSource other);
int generic_rule_factory_count(void);
int generic_rule_direct_observe(GenericRuleSource *box);
GenericRuleSource generic_rule_tracked_source(GenericRuleSource *box);
void generic_rule_expect_exit(int drops);
int generic_rule_variadic(int base, ...);
