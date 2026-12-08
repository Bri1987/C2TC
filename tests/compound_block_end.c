int main(void) {
    int *p = 0;
    { p = &(int){5}; *p += 1; }
    return *p;
}
