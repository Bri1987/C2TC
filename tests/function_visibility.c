#define PUBLIC(type) __attribute__((visibility("default"))) type
#define LOCAL static __attribute__((unused))

__attribute__((warn_unused_result, const))
PUBLIC(int) exported(int value) { return value + 1; }

int trailing(int value) __attribute__((visibility("default")));
int trailing(int value) { return value + 2; }

__attribute__((visibility("hidden"), pure))
int hidden(int value) { return value + 3; }

/* These return declarators must be rebuilt rather than edited in place. */
__attribute__((visibility("default"), warn_unused_result))
int (*get_callback(void))(int) { return exported; }

__attribute__((visibility("hidden")))
int (*get_hidden_callback(void))(int) { return hidden; }

LOCAL int (*get_local_callback(void))(int) { return trailing; }

static int native_pointer_precondition(const int *value)
    __attribute__((nonnull(1)));
static int native_pointer_precondition(const int *value) { return *value; }

int main(void) {
    int value = 5;
    if (native_pointer_precondition(&value) != 5) return 1;
    return exported(1) != 2 || trailing(1) != 3 || hidden(1) != 4 ||
           get_callback()(2) != 3 || get_hidden_callback()(2) != 5 ||
           get_local_callback()(2) != 4;
}
