int shared_update(void *erased) {
    int *(*rows)[2] = erased;
    *rows[1][1] += 2;
    return *rows[1][1];
}
