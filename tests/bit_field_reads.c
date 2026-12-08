struct Property {
    int category;
    unsigned boundclass : 6;
    unsigned width : 2;
    signed int delta : 5;
};

static const struct Property properties[] = {
    {11, 2, 1, -9},
    {22, 63, 3, -12},
};

static const struct Property *pick(unsigned index, int *visits) {
    ++*visits;
    return properties + index;
}

static const struct Property *at(unsigned index) {
    return properties + index;
}

static int boundclass(unsigned index) {
    return at(index)->boundclass;
}

static int check(const struct Property *property) {
    if (property[1].category != 22 || property[1].width != 3 ||
        property[1].delta != -12)
        return 1;
    /* An unsigned six-bit field promotes to int in this expression. */
    return property[1].boundclass - 64 >= 0;
}

int main(void) {
    int visits = 0;
    return check(properties) || pick(1, &visits)->boundclass != 63 ||
           visits != 1 || boundclass(1) != 63;
}
