static _Atomic(unsigned) count = 4, limit = 8;
_Atomic(int) shared;

static unsigned next(void) { return count + 1; }

int main(void) {
    shared = -3;
    count = next();
    ++count;
    return count != 6 || limit != 8 || shared != -3;
}
