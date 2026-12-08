int main(void) {
    int total = 0;
    for (int i = 0; i < 5; ++i) {
        switch (i) {
        case 0: total += 10; break;
        case 1: continue;
        case 2:
            switch (i) { case 2: continue; default: break; }
            break;
        case 3:
            for (int j = 0; j < 3; ++j) {
                if (j == 1) continue;
                total += j;
            }
            break;
        default: total += 100;
        }
        total += 1;
    }
    int x = 0;
    while (x++ < 3) {
        switch (x) { case 1: continue; case 2: total += 5; break; default: break; }
        total += 2;
    }
    int d = 0;
    do {
        ++d;
        switch (d) { case 1: continue; default: total += d; }
    } while (d < 2);
    int selector = 0;
    switch (selector++) { case 0: break; default: return 1; }
    switch (selector++) {}
    return total != 126 || x != 4 || d != 2 || selector != 2;
}
