union Number { int integer; unsigned char bytes[4]; };
int main(void) { union Number value = {.integer = 3}; return value.bytes[4]; }
