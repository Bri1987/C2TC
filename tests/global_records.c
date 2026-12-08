struct Item { long value; int *link; int samples[3]; };
static int target = 8;
static struct Item item = { 12, &target, { 2, 4 } };
static long matrix[2][3] = { { 1, 2 }, { 3, 4, 5 } };
static char text[] = "abc";

static int use(void) {
    static struct Item cached = { 20, &target, { 3, 5, 7 } };
    cached.value += item.value;
    (*cached.link)++;
    return cached.value + cached.samples[2];
}

int main(void) {
    if (item.samples[2] != 0 || matrix[0][2] != 0 || text[3] != '\0') return 1;
    long *field = &item.value;
    *field += 2;
    item.samples[2] = 9;
    matrix[0][2] = 6;
    text[1] = 'B';
    int first = use();
    int second = use();
    return !(item.value == 14 && target == 10 && first == 41 && second == 55 &&
             item.samples[2] == 9 && matrix[0][2] == 6 && text[1] == 'B');
}
