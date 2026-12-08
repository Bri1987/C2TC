int main(int argc, char **argv) {
    if (argc != 3) return argc - 3;
    if (!argv || !argv[0] || !argv[1] || !argv[2] || argv[argc]) return 1;
    char *first = argv[1];
    char previous = first[0];
    first[0] = 'x';
    if (argv[1][0] != 'x') return 2;
    first[0] = previous;
    argv[1] = argv[2];
    if (argv[1] != argv[2] || first[0] != previous) return 3;
    return 0;
}
