static int load(int *value) { return *value; }

static int assignments(int seed) {
    int x = seed;
    int simple = (x = 5);
    int compound = (x += 3);
    int prefix = ++x;
    int postfix = x--;
    short scaled = 2;
    scaled *= 1.9;
    unsigned char byte = 250;
    byte += 10;
    unsigned char wrapped = 255;
    int post_wrap = wrapped++;
    int pre_wrap = --wrapped;
    wrapped++;
    _Bool truth = 0;
    truth += 2;
    int comma = (x = 4, x += 2, x);
    (void)(x += 1);
    int left = 0, right = 0;
    int sum = (left = 2) + (right = 3);
    int skipped = (left++ == 99 && right++);
    /* 原生左值的 RHS 仍可受检读取、调用及清理临时 Ptr。 */
    int referent = 6;
    int *source = &referent;
    int scalar = 0;
    scalar = *source;
    int updated = (scalar += *source);
    int assigned = (scalar = load(source));
    if (updated != 12 || assigned != 6 || scalar != 6 || *source != 6) return 2;
    return simple != 5 || compound != 8 || prefix != 9 || postfix != 9 ||
           scaled != 3 || byte != 4 || post_wrap != 255 || pre_wrap != 255 ||
           wrapped != 0 || truth != 1 || comma != 6 || x != 7 ||
           sum != 5 || left != 3 || right != 3 || skipped != 0;
}
int main(void) { return assignments(0); }
