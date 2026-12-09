enum Color { RED = 1, RED_ALIAS = 1, BLUE = 7 };
enum State { NEGATIVE = -3, NEXT, READY = 17 };
enum Wide { WIDE_ZERO, WIDE_MAX = 18446744073709551615ULL };
enum Forward;
static int read_forward(enum Forward *p);
enum Forward { FORWARD_ZERO, FORWARD_VALUE = 6 };
static int read_forward(enum Forward *p) { return *p; }

static enum { MODE_OFF = 2, MODE_ON = 5 } mode = MODE_OFF, next_mode = MODE_ON;

int main(void) {
    if (mode != MODE_OFF || next_mode != MODE_ON) return 3;
    mode = next_mode;
    if (mode != MODE_ON) return 4;
    enum Color color = RED;
    enum State state = NEXT;
    enum Color non_named = (enum Color)2;
    enum Color zero = { 0 };
    enum State truncated = (enum State)-2.8;
    enum Wide wide = WIDE_MAX;
    color = BLUE;
    state += 2;
    int branch = 0;
    switch (color) {
    case RED_ALIAS: branch = 1; break;
    case BLUE: branch = 2; break;
    default: branch = 3; break;
    }
    enum { LOCAL_LOW = 2, LOCAL_HIGH = 5 } local = LOCAL_HIGH;
    enum State *pointer = &state;
    (*pointer)++;
    enum Forward forward = FORWARD_VALUE;
    if (read_forward(&forward) != 6) return 2;
    return (color != BLUE) + (state != 1) + (non_named != 2)
        + (zero != 0) + (branch != 2) + (local != LOCAL_LOW + 3)
        + ((unsigned long long)wide != 18446744073709551615ULL)
        + (RED < -1)
        + (truncated != -2)
        + (sizeof(color) != sizeof(unsigned int));
}
