typedef int Function(int);
typedef int (*Callback)(int);
typedef int Row[3];
typedef int (*RowPointer)[3];

static int answer() { return 42; }
static int (*get_answer)(void) = answer;
static int increment(int x) { return x + 1; }
static int global_values[2] = {7, 8};
static int (*global_callback)(int) = increment;

struct Holder {
    int values[2];
    int (*callback)(int);
};

static int invoke(int (*callback)(int), int x) { return callback(x); }
static int invoke_row(int (*row)[3]) { return (*row)[1]; }
static int shared_row[3] = {11, 13, 17};
static int (*select_callback(int mode))(int);
static int (*select_callback(int mode))(int) {
    (void)mode;
    return increment;
}
static int (*select_row(void))[3] { return &shared_row; }
static int (*(*select_factory(void))(void))[3] { return select_row; }

int main(void) {
    typedef int Local;
    Local local_values[2] = {5, 6};
    int plain[3] = {1, 2, 3};
    const int readonly[2] = {4, 5};
    int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int (*row)[3] = &matrix[1];
    int (*callbacks[2])(int) = {increment, increment};
    int (**table)(int) = callbacks;
    int (*const fixed_callback)(int) = increment;
    int value = 6;
    int *const fixed_pointer = &value;
    *fixed_pointer += 1;
    struct Holder holder = {{3, 4}, increment};
    Callback callback = increment;
    Function *other = increment;
    Row alias = {8, 9, 10};
    RowPointer pointer = &alias;
    int (*(*provider)(int))(int) = select_callback;
    int (*(*get_row)(void))[3] = select_row;
    return get_answer() != 42 || local_values[1] != 6 || plain[2] != 3 || readonly[1] != 5 || (*row)[2] != 6 ||
           callbacks[0](3) != 4 || (*table)(4) != 5 || fixed_callback(5) != 6 || value != 7 ||
           holder.values[1] != 4 || holder.callback(2) != 3 ||
           callback(5) != 6 || other(6) != 7 || (*pointer)[1] != 9 ||
           global_values[1] != 8 || global_callback(7) != 8 ||
           invoke(increment, 8) != 9 || invoke_row(row) != 5 ||
           select_callback(0)(3) != 4 || (*select_row())[1] != 13 ||
           (*select_factory()())[2] != 17 || provider(0)(5) != 6 ||
           (*get_row())[0] != 11;
}
