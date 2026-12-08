#include <string.h>

struct Inner { int values[3]; };
struct Outer { struct Inner inner; int rows[2][3]; char name[4]; };
struct Holder { const int *pointer; };
struct Pair { const int *left; const int *right; };

static int calls;
static const int *saved;

static struct Outer make(int start) {
    ++calls;
    return (struct Outer){{{start, start + 1, start + 2}},
                         {{1, 2, 3}, {4, 5, 6}}, "abc"};
}
static int sum(const int *p) { return p[0] + p[1] + p[2]; }
static int two(const int *p, const int *q) { return sum(p) + sum(q); }
static int through_pair(struct Pair pair) { return two(pair.left, pair.right); }
static int remember(const int *p) { saved = p; return 0; }
static const int *echo(const int *p) { return p; }
static int outside(const int *p) { return p[3]; }
static int direct_return(void) { return sum(make(2).inner.values); }
static void ignored(void) { remember(make(7).inner.values); }

int main(int argc, char **argv) {
    if (sum(make(1).inner.values) != 6 || calls != 1) return 1;
    if (two(make(2).inner.values, make(3).rows[1]) != 24 || calls != 3) return 2;
    if (strlen(make(4).name) != 3 || calls != 4) return 3;
    int index = 0;
    if (sum(make(5).rows[index++]) != 6 || index != 1 || calls != 5) return 4;
    if ((remember(make(6).inner.values), sum(saved)) != 21 || calls != 6) return 5;
    if (0 && sum(make(99).inner.values)) return 6;
    if (calls != 6) return 7;
    int fallback[3] = {10, 11, 12};
    for (int choose = 0; choose < 2; ++choose) {
        int result = sum(choose ? make(8).inner.values : fallback);
        if (result != (choose ? 27 : 33)) return 8;
    }
    if (calls != 7) return 9;
    int values[2] = {sum(make(1).inner.values), sum(make(2).inner.values)};
    if (values[0] != 6 || values[1] != 9 || calls != 9) return 10;
    int total = 0;
    for (int i = 0; i < 3; ++i) total += sum(make(i).inner.values);
    if (total != 18 || calls != 12 || direct_return() != 9) return 11;
    if (calls != 13) return 12;
    ignored();
    if (calls != 14) return 13;
    if (sum(((struct Holder){make(9).inner.values}).pointer) != 30 || calls != 15) return 14;
    int remaining = 2, iterations = 0;
    while (sum(make(0).inner.values) && remaining-- > 0) ++iterations;
    if (iterations != 2 || remaining != -1 || calls != 18) return 15;
    echo(make(1).inner.values);
    if (calls != 19) return 16;
    // Both temporary owners must outlive construction of the argument record.
    if (through_pair((struct Pair){make(1).inner.values, make(2).rows[0]}) != 12 ||
        calls != 21) return 17;
    if (argc > 1) {
        if (argv[1][0] == 'd') { remember(make(1).inner.values); return sum(saved); }
        if (argv[1][0] == 'o') return outside(make(1).inner.values);
        if (argv[1][0] == 'i') {
            struct Holder holder = {make(1).inner.values};
            return sum(holder.pointer);
        }
        if (argv[1][0] == 'c') {
            int once = 1;
            while ((remember(make(1).inner.values), once--)) return sum(saved);
        }
        return 90;
    }
    return 0;
}
