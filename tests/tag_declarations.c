enum __attribute__((deprecated, unused)) Status { READY = 42 };

struct __attribute__((unused, visibility("hidden"))) Native {
    int value;
};

struct __attribute__((deprecated, unused)) Owned {
    int *value;
};

struct Forward;
struct Forward produce(void);
void consume(struct Forward);

int main(void) {
    enum Status status = READY;
    struct Native native = {status};
    struct Owned owned = {&native.value};
    return *owned.value != 42;
}
