#include "shared.h"
GenericRuleSource *get_shared(void) { return &shared.box; }
GenericRuleSource *get_alias(void) { extern GenericRuleSource *alias; return alias; }
void set_shared(int value) {
    extern struct SharedEnvelope shared;
    generic_rule_set(&shared.box, value);
}
