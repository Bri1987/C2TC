static int *escape(void) {
    struct Local { int value; } local = {5};
    return &local.value;
}
int main(void) { int *p = escape(); return *p; }
