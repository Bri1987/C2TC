#include "repeat.h"
#include "value.h"

#define ELEMENT 7
static const int first[] = {
#include "values.h"
};
#define FUNCTION first_value
#include "func.h"
#undef FUNCTION
#undef ELEMENT
#define ELEMENT 13
static const int second[] = {
#include "values.h"
};

#define FUNCTION second_value
#include "func.h"

int check(void);

int main(void) {
    return check() + first[1] + second[0] != REPEAT_VALUE + 7 ||
           first_value() != 7 || second_value() != 13;
}
