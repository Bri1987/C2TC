int main(void) {
    unsigned int word = 0x11223344u;
    unsigned char *bytes = (unsigned char *)&word;
    unsigned char first = bytes[0];
    unsigned char last = bytes[sizeof(word) - 1];
    bytes[0] = (unsigned char)(first ^ 0xffu);
    if (word == 0x11223344u || bytes[0] != (unsigned char)(first ^ 0xffu)) return 1;
    if (bytes[sizeof(word) - 1] != last) return 2;
    unsigned int *again = (unsigned int *)bytes;
    if (*again != word) return 3;
    *again = 0x55667788u;
    if (word != 0x55667788u) return 4;
    const unsigned int *qualified = (const unsigned int *)&word;
    unsigned int *mutable_again = (unsigned int *)qualified;
    *mutable_again += 1;
    if (word != 0x55667789u) return 5;
    unsigned int values[3] = {10, 20, 30};
    unsigned char *middle = (unsigned char *)(values + 1);
    unsigned int *restored = (unsigned int *)(void *)middle;
    if (*restored != 20) return 6;
    *restored = 25;
    if (values[0] != 10 || values[1] != 25 || values[2] != 30) return 7;
    const unsigned char *text = (const unsigned char *)"hi";
    if (text[0] != 'h' || text[1] != 'i' || text[2] != 0) return 8;
    return 0;
}
