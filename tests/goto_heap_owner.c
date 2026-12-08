#include <stdlib.h>

#ifndef GOTO_ERROR
#define GOTO_ERROR 0
#endif

/* 正常路径与漏 free 路径使用同一组 goto，检查既有 HeapOwner。 */
int main(void) {
    int *value = malloc(sizeof(int));
    if (!value) return 1;
    *value = 42;
    for (int i = 0; i < 2; ++i) {
        if (i == 1) goto cleanup;
    }
cleanup:
    if (GOTO_ERROR == 1) goto done;
    free(value);
done:
    if (GOTO_ERROR == 2) return *value;
    if (GOTO_ERROR == 3) free(value);
    return 0;
}
