static int step(int state, int repeat) {
    int total = 0;
    switch (state) {
        case 0:
            do {
                total += 5;
                case 1:
                    total += 2;
            } while (--repeat);
            break;
        default:
            total = -1;
    }
    return total;
}

static int sum(const int *values) { return values[0] + values[1]; }

static int resume_into_owner_block(int resume) {
    int result = 0;
    switch (resume) {
        case 0:
            do {
                int values[2] = {10, 20};
                case 1:
                    values[0] = 19;
                    values[1] = 23;
                    result = sum(values);
            } while (0);
            break;
    }
    return result;
}

static int jump_into_owner_block(int resume) {
    int result = 0;
    if (resume) {
        int first[2] = {4, 7};
        result = sum(first);
        goto after_initializer;
    }
    {
        int values[2] = {19, 23};
        result += sum(values);
        after_initializer:
        values[0] = 3;
        values[1] = 5;
        result += sum(values);
    }
    return result;
}

static int nested_backedge(int shortcut) {
    int values[2] = {10, 20};
    int result = sum(values);
    int iteration = 0;
    if (shortcut)
        goto inside;
    {
        result += 2;
        inside:
        result += 3;
    }
    if (iteration++ == 0)
        goto inside;
    return result;
}

static int forward_in_switch(int state, int shortcut) {
    int total = 0;
    int *result = &total;
    int iterations = 2;
    switch (state) {
        case 0:
            if (shortcut)
                goto finish;
            do {
                *result += 5;
                case 1:
                    *result += 2;
            } while (--iterations);
            break;
        finish:
            *result = 9;
            break;
    }
    return *result;
}

int main(void) {
    return step(0, 3) != 21 || step(1, 3) != 16 || step(2, 3) != -1 ||
           resume_into_owner_block(0) != 42 || resume_into_owner_block(1) != 42 ||
           jump_into_owner_block(0) != 50 || jump_into_owner_block(1) != 19 ||
           nested_backedge(0) != 38 || nested_backedge(1) != 36 ||
           forward_in_switch(0, 0) != 14 || forward_in_switch(0, 1) != 9 ||
           forward_in_switch(1, 0) != 9;
}
