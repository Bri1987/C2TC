union Number { int integer; unsigned char bytes[4]; };
union Number make_number(int value);
void bump_number(union Number *value);
