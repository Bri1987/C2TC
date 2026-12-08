#define LETTER 'A'
#define AS_LITERAL(value) value

static const char *message(void) { return "a\0b"; }
static int length(const char *text) {
    int i = 0;
    while (text[i] != 0) ++i;
    return i;
}
int main(void) {
    const char *first = message();
    const char *same = message();
    if (first != same || first[0] != 'a' || first[1] != 0 || first[2] != 'b' || first[3] != 0) return 1;
    const char *empty = "";
    if (empty[0] != 0 || length(empty) != 0 || length(first) != 1) return 2;
    if ("abc"[2] != 'c' || "abc"[3] != 0 || sizeof("a\0b") != 4) return 3;
    const char *high = "\xe9";
    if (high[0] != -23 || high[1] != 0) return 4;
    const char *joined = "ab" "cd";
    if (length(joined) != 4 || joined[2] != 'c') return 5;
    char copy[4] = "abc";
    const char *original = "abc";
    copy[0] = 'x';
    if (original[0] != 'a' || copy[0] != 'x') return 6;
    const char *items[3] = {"ab", "", "a\0b"};
    if (items[0][1] != 'b' || items[1][0] != 0 || items[2][2] != 'b') return 7;
    const char *chosen = first[0] == 'a' ? message() : "other";
    if (chosen[2] != 'b') return 8;
    const char *middle = &"xyz"[1];
    if (middle[0] != 'y' || middle[1] != 'z' || middle[2] != 0) return 9;
    for (int i = 0; i < 20; ++i) {
        const char *repeated = message();
        if (repeated != first || repeated[2] != 'b') return 10;
    }
    /* 原生字符串初始化保留截断尾零、补零、嵌入零和各字符宽度。 */
    char exact[3] = "abc";
    char padded[6] = "a\0b";
    unsigned char octets[3] = "\x80z";
    char escaped[] = "\n\"\\";
    unsigned short two_units[3] = u"\U0001f642";
    unsigned int four_units[2] = U"\U0001f642";
    int wide_units[3] = L"a\0";
    if (sizeof(exact) != 3 || exact[2] != 'c' || padded[2] != 'b' || padded[5] != 0) return 11;
    if (octets[0] != 128 || octets[1] != 'z' || octets[2] != 0) return 12;
    if (escaped[0] != '\n' || escaped[1] != '"' || escaped[2] != '\\' || escaped[3] != 0) return 13;
    if (two_units[0] != 0xd83d || two_units[1] != 0xde42 || two_units[2] != 0) return 14;
    if (four_units[0] != 0x1f642 || four_units[1] != 0 || wide_units[0] != L'a' || wide_units[2] != 0) return 15;
    if (u'\u4e2d' != 0x4e2d || U'\U0001f642' != 0x1f642 || 'AB' != 0x4142) return 16;
    if (LETTER != 65 || AS_LITERAL('Z') != 90) return 17;
    return 0;
}
