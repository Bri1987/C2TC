static int *escape(void) { return (int[]){7, 8}; }
int main(void) { int *p = escape(); return p[0]; }
