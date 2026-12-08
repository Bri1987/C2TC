int main(void) {
    int *retired;
    for (int local = 3;;) {
        retired = &local;
        break;
    }
    return *retired;
}
