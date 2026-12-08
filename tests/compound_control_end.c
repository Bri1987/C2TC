int main(void) {
    int *p = 0, count = 0;
    while ((p = &(int){++count}) && count < 2) { if (*p != 1) return 1; }
    return *p;
}
