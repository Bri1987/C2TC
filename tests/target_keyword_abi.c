/* The translated spelling changes while native C callers retain the ABI. */
extern int operator(int);
extern int constexpr;

int main(void) {
    return operator(5) != 8 || constexpr != 3;
}
