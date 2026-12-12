/* C11 identifiers that are keywords only in the TrustC target. */
struct Keywords {
    int nullptr;
    int nullptr_;
    int constexpr;
    int constexpr_;
    int operator;
    int Ptr;
    int let;
    int let_;
    int clone, clone_, default_value, byte_repr, record;
    int locate, locate_mut, len_at, to_repr, from_repr, to_va_arg, get_va_arg;
    int c2tc_encode, c2tc_decode, c2tc_va_clone;
    int This, This_, this;
};

static int read_keywords(int constexpr, const struct Keywords *value) {
    return constexpr + value->nullptr + value->nullptr_ + value->operator;
}

int operator(int value) { return value + 1; }
int operator_(int value) { return value + 2; }
int constexpr = 10;
static int get_value(void) { return 7; }

int main(void) {
    struct Keywords value = {1, 2, 3, 4, 5, 6, 7, 8,
                            9, 10, 11, 12, 13, 14, 15, 16,
                            17, 18, 19, 20, 21, 22, 23, 24, 25, 26};
    int Ptr = 1, Ptr_ = 2, int32_t = 3;
    int C2TCFn0 = 4, C2TCFn0_ = 5, c2tc_ptr_read_at_owned = 6;
    int BorrowRef = 7, BorrowMut = 8, C2TCStrongRoot = 9;
    int (*call)(void) = get_value;
    int *pointer = &Ptr;
    return read_keywords(value.constexpr, &value) != 11
        || value.constexpr_ != 4 || value.Ptr != 6
        || value.let != 7 || value.let_ != 8
        || operator(8) != 9 || operator_(8) != 10 || constexpr != 10
        || *pointer != 1 || Ptr_ != 2 || int32_t != 3
        || call() != 7 || C2TCFn0 != 4 || C2TCFn0_ != 5 || c2tc_ptr_read_at_owned != 6
        || BorrowRef != 7 || BorrowMut != 8 || C2TCStrongRoot != 9
        || value.clone != 9 || value.clone_ != 10
        || value.default_value != 11 || value.byte_repr != 12 || value.record != 13
        || value.locate != 14 || value.locate_mut != 15 || value.len_at != 16
        || value.to_repr != 17 || value.from_repr != 18 || value.to_va_arg != 19
        || value.get_va_arg != 20 || value.c2tc_encode != 21
        || value.c2tc_decode != 22 || value.c2tc_va_clone != 23
        || value.This != 24 || value.This_ != 25 || value.this != 26;
}
