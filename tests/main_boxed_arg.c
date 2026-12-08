/* A boxed argc still needs a separate raw entry parameter. */
int main(int argc, char **argv) {
    int *p = &argc;
    *p += 4;
    return argc - 5;
}
