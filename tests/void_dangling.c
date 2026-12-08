static void *expired(void) {
    int local = 7;
    return &local;
}
int main(void) {
    int *value = expired();
    return *value;
}
