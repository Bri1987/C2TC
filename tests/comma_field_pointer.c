struct Entry { int value; };

static int read_entry(struct Entry *pointer) {
    struct Entry *selected = 0;
    return ((void)(selected = pointer), selected + 0)->value;
}

int main(void) {
    struct Entry entry = {47};
    return read_entry(&entry) != 47;
}
