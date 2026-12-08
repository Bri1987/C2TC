/* 覆盖三种浮点宽度、前后缀结果，以及有副作用下标的单次求值。 */
#define CHECK_FLOAT(Type, name) \
static int name(void) { \
    Type value = (Type)1.5; \
    Type before = value++; \
    Type after = ++value; \
    if (before != (Type)1.5 || after != (Type)3.5) return 1; \
    before = value--; \
    after = --value; \
    if (before != (Type)3.5 || after != (Type)1.5) return 2; \
    ++value; value++; --value; value--; \
    Type slots[2] = {(Type)2.5, (Type)4.5}; \
    int index = 0; \
    before = slots[index++]++; \
    return value != (Type)1.5 || before != (Type)2.5 || \
           slots[0] != (Type)3.5 || slots[1] != (Type)4.5 || index != 1; \
}

CHECK_FLOAT(float, check_float)
CHECK_FLOAT(double, check_double)
CHECK_FLOAT(long double, check_long_double)

int main(void) { return check_float() || check_double() || check_long_double(); }
