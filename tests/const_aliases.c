typedef int *const Fixed;
typedef int (*const FixedCallback)(int);
static int next(int x) { return x + 1; }
int main(void) {
    int number = 3;
    int *mutable = &number;
    int *const fixed = &number;
    int *const *chain = &fixed;
    const int *readonly = &number;
    const int **reads = &readonly;
    Fixed alias = &number;
    FixedCallback callback = next;
    **chain = 7;
    *alias = 9;
    {
        typedef int *const LocalFixed;
        LocalFixed local = &number;
        *local = 13;
    }
    return **reads != 13 || *mutable != 13 || callback(2) != 3;
}
