/* L01 from SECURITY_REPORT.md: error-path allocation leak.
 * Keep the business function unchanged; main selects and verifies its result. */
#include <stdlib.h>
#include <string.h>

int kclab_bug_leak_on_error(int fail)
{
    char *journal = malloc(256);
    if (journal == NULL) {
        return -1;
    }
    memset(journal, 0, 256);
    if (fail) {
        /* Intentional leak: the error path does not release journal. */
        return -2;
    }
    int result = journal[0];
    free(journal);
    return result;
}

int main(int argc, char **argv)
{
    (void)argv;
    int fail = argc > 1;
    int result = kclab_bug_leak_on_error(fail);
    /* Exit zero means the expected business result, not absence of a leak. */
    return result == (fail ? -2 : 0) ? 0 : 1;
}
