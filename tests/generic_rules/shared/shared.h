#ifndef GENERIC_RULES_SHARED_H
#define GENERIC_RULES_SHARED_H
#include "input.h"
struct SharedEnvelope { GenericRuleSource box; };
extern struct SharedEnvelope shared;
extern GenericRuleSource *alias;
GenericRuleSource *get_shared(void);
GenericRuleSource *get_alias(void);
void set_shared(int value);
#endif
