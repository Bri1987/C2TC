#include "shared.h"
struct SharedEnvelope shared;
GenericRuleSource *alias = &shared.box;
int main(void) {
    if (alias != get_shared() || alias != get_alias() || generic_rule_read(alias)) return 1;
    set_shared(81);
    if (generic_rule_read(alias) != 81) return 2;
    generic_rule_set(alias, 92);
    return generic_rule_read(get_shared()) != 92;
}
