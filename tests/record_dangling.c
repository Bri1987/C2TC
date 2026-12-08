struct Pair { int x, y; };
static int *escape(void) { struct Pair value = {3, 4}; return &value.y; }
int main(void) { int *pointer = escape(); return *pointer; }
