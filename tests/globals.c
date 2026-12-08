extern long count;
void optional_hook(void);
int optional_pointer_hook(int *value);
long count;
long count = 5;
long *counter_address = &count;
static long *addresses[2] = { &count, &count };
static int zero;
extern int tentative;
int tentative;
extern int tentative;
const unsigned int step = 3;
int *selected;

static int tick(void) {
    static int counter = 7;
    static int *saved = &counter;
    *saved += step;
    return counter;
}

static void add(long delta) {
    extern long count;
    count += delta;
}

int main(void) {
    if (zero != 0 || selected != 0 || tentative != 0) return 1;
    tentative = 9;
    selected = &zero;
    *selected = tick();
    add(tick());
    int third = tick();
    return !(tentative == 9 && count == 18 && zero == 10 && third == 16 &&
             *counter_address == 18 && addresses[0] == addresses[1]);
}
