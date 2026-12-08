static const struct {
    int limit;
    int value;
} levels[] = {{1, 3}, {4, 7}, {8, 11}};

static int find_level(int key) {
    for (unsigned i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i)
        if (levels[i].limit >= key)
            return levels[i].value;
    return -1;
}

static int local_table(unsigned long index) {
    typedef unsigned short LevelCode;
    struct Entry {
        LevelCode code;
        int values[2];
    };
    static const struct Entry table[] = {{4, {2, 3}}, {5, {6, 7}}};
    return table[index].code + table[index].values[1];
}

int main(void) {
    return find_level(1) != 3 || find_level(2) != 7 ||
           find_level(8) != 11 || find_level(9) != -1 ||
           local_table(0) != 7 || local_table(1) != 12;
}
