static int *observed;
static int tail_read(void) { return *observed; }
static int tail_direct(void) { return 7; }
static int tail_nested(void) { { { return 11; } } }

/* 仍先求值受检读取/调用，再清理持有源对象的局部Value。 */
static int tail_checked(void) {
    int local = 17;
    int *alias = &local;
    return *alias;
}
static int tail_call(void) {
    int local = 19;
    observed = &local;
    return tail_read();
}

static int tail_null(void) { return 31; ; ; }
static int tail_nested_null(void) { { { return 43; ; ; } ; } ; }

static int tail_complete(int take) { if (take) return 47; else return 53; }
static int tail_complete_nested(int take, int other) {
    if (take) { if (other) return 59; else { return 61; ; } }
    else { return 67; }
    ;
}
static int tail_complete_owned(int take) {
    int local = 71;
    int *alias = &local;
    if (take) return *alias;
    else return *alias + 2;
}
static int tail_complete_after_prefix(int take) {
    if (take < 0) return 79;
    { if (take) return 83; else return 89; }
    ;
}

/* 未覆盖的分支、空块、仅空语句及标签状态机仍保留原检查。 */
static int tail_conditional(int take) { if (take) return 23; ; ; }
static int tail_empty(int take) { if (take) return 29; {} }
static int tail_only_null(void) { ; ; }
static int tail_goto(void) { goto done; done: ; return 37; ; }
static int tail_label(void) { unused: ; return 41; ; }

int main(void) {
#ifdef C2TC_RETURN_FALLTHROUGH
    return tail_conditional(0);
#endif
    if (tail_direct() != 7 || tail_nested() != 11 || tail_checked() != 17 ||
        tail_call() != 19 || tail_conditional(1) != 23 || tail_empty(1) != 29 ||
        tail_null() != 31 || tail_nested_null() != 43 ||
        tail_complete(1) != 47 || tail_complete(0) != 53 ||
        tail_complete_nested(1, 1) != 59 || tail_complete_nested(1, 0) != 61 ||
        tail_complete_nested(0, 0) != 67 || tail_complete_owned(1) != 71 ||
        tail_complete_owned(0) != 73 || tail_complete_after_prefix(-1) != 79 ||
        tail_complete_after_prefix(1) != 83 || tail_complete_after_prefix(0) != 89 ||
        tail_goto() != 37 || tail_label() != 41) return 1;
    observed = 0;
#ifndef C2TC_IMPLICIT_MAIN
    return 0;
#endif
}
