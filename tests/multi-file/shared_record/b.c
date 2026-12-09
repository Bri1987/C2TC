struct Shared {
    /* Match the other translation unit's fields. */
    int *value;
    unsigned count;
};

int read_shared(const struct Shared *item) {
    return *item->value + (int)item->count;
}
