int main(void) {
    int value = 7;
    unsigned char *bytes = (unsigned char *)&value;
    return bytes[sizeof(value)];
}
