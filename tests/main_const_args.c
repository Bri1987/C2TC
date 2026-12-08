int main(int argc, const char **argv) {
    if (argc != 2 || argv[2] != 0 || argv[1][0] != 'h') return 1;
    const char *argument = argv[1];
    argv[0] = argument;
    return argv[0][4] != 'o';
}
