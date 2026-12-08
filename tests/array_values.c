int main(void) {
    int values[6] = {[1] = 2, [4] = 5};
    values[0] = 1;
    values[values[0]] += 3;
    if (values[0] != 1 || values[1] != 5 || values[2] != 0 || values[5] != 0) return 1;
    int i = 0;
    if (values[i++]++ != 1 || i != 1 || values[0] != 2) return 2;
    short small[2] = {2, 4};
    small[0] *= 1.9;
    if (small[0] != 3 || (small[1] = 8) != 8) return 3;
    char exact[3] = "abc";
    char padded[6] = "ab";
    unsigned char bytes[3] = "\x80";
    if (exact[2] != 'c' || padded[2] != 0 || padded[5] != 0 || bytes[0] != 128 || bytes[2] != 0) return 4;
    int zero[3];
    zero[0] = 4;
    if (zero[0] != 4 || sizeof(values) != 6 * sizeof(int) || sizeof(exact) != 3) return 5;
    return 0;
}
