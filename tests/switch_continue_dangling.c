#ifndef CONTINUE_MODE
#define CONTINUE_MODE 0
#endif
int main(void) {
    int *escaped = 0;
    int index = 0;
#if CONTINUE_MODE == 2
    int *step = &index;
    for (*step = 0; *step < 1; ++*step) {
#elif CONTINUE_MODE == 1
    do {
        ++index;
#else
    while (index < 1) {
        ++index;
#endif
        int local = 7;
        escaped = &local;
        switch (1) {
        case 1:
            switch (1) { case 1: continue; default: break; }
            break;
        default: break;
        }
#if CONTINUE_MODE == 1
    } while (index < 1);
#else
    }
#endif
    return *escaped;
}
