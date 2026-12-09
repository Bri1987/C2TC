#include <wchar.h>

static int context(void) {
    const char *name = __func__;
    const char *builtin = __builtin_FUNCTION();
    const char *file = __builtin_FILE();
    if (name[0] != 'c' || name[6] != 't' || name[7] != 0 || sizeof(__func__) != 8) return 1;
    if (builtin[0] != 'c' || builtin[7] != 0 || file[0] == 0 || __func__[0] != 'c') return 2;
    if (__builtin_LINE() != __LINE__) return 3;
    const char *preprocessed_file = __FILE__;
    int at = 0;
    while (file[at] != 0 && file[at] == preprocessed_file[at]) ++at;
    if (file[at] != preprocessed_file[at]) return 8;
    const unsigned short *two = u"\U0001f642";
    const unsigned int *four = U"\U0001f642";
    const int *wide = L"\u4e2d";
    if (two[0] != 0xd83d || two[1] != 0xde42 || two[2] != 0) return 4;
    if (four[0] != 0x1f642 || four[1] != 0 || wide[0] != 0x4e2d || wide[1] != 0) return 5;
    if (sizeof(u"\U0001f642") != 6 || sizeof(U"\U0001f642") != 8) return 6;
    const unsigned short *embedded = u"a\0b";
    if (embedded[2] != 'b' || embedded[3] != 0) return 7;
#if defined(__has_attribute)
#if __has_attribute(uninitialized)
    __attribute__((uninitialized))
#endif
#endif
    wchar_t copied[4];
    if (wcscpy(copied, L"\u4e2da") != copied || wcslen(copied) != 2) return 9;
    if (wcscmp(copied, L"\u4e2da") != 0 || wcscmp(copied, L"\u4e2db") >= 0) return 10;
    const wchar_t bounded[2] = {L'\u4e2d', L'a'};
    if (wcsncmp(copied, bounded, 2) != 0 || wcsncmp(copied, L"\u4e2db", 2) >= 0)
        return 11;
    return 0;
}
int main(void) { return context(); }
