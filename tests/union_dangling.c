union Number { int integer; };
static int *escape(void) { union Number local = {.integer = 3}; return &local.integer; }
int main(void) { return *escape(); }
