extern int optional_platform_function(int *value);

static int mark(int *value) {
    ++*value;
    return *value;
}

int main(void) {
    int observed = 0;
    if (mark(&observed) && sizeof("disabled") == 1)
        optional_platform_function(&observed);
    else
        observed += 2;
    if (0)
        optional_platform_function(&observed);
    goto entered;
    if (0) {
    entered:
        observed += 4;
    }
    switch (2) {
        if (0) {
        case 2:
            observed += 8;
        }
        break;
    }
    return observed != 15;
}
