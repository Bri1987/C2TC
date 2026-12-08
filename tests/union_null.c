union Number { int integer; };
int main(void) { union Number *pointer = 0; return pointer->integer; }
