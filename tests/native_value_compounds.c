struct Pair { int x, y; };
struct Nested { struct Pair pair; int last; };
enum Status { ERROR = 1 };
struct StatusInfo { enum Status code; int offset; };
struct Owner { struct StatusInfo status; int *pointer; };

static int default_status(void) {
    struct Owner owner = {.pointer = 0};
    return owner.status.code != (enum Status)0 || owner.status.offset != 0;
}

static int scalar(int n) { return (int){n + 1}; }
static struct Pair record(int n) { return ((struct Pair){n, n + 1}); }
static struct Nested nested(int n) {
    return (struct Nested){(struct Pair){n, n + 1}, n + 2};
}
static struct Nested designated(int n) {
    return (struct Nested){.last = n + 2, .pair = (struct Pair){.y = n + 1, .x = n}};
}
static int counted(int *calls, int n) { ++*calls; return n; }
static int called_value(int *calls, int n) {
    return (int){counted(calls, n)};
}
static int local_value(int n) { return (int){++n}; }

int main(void) {
    struct Pair p = record(3);
    struct Nested n = nested(4);
    struct Nested d = designated(5);
    if (scalar(p.x) != p.y || n.pair.x != 4 || n.pair.y != 5 || n.last != 6)
        return 1;
    if (d.pair.x != 5 || d.pair.y != 6 || d.last != 7) return 6;
    if (local_value(6) != 7) return 2;
    int total = 0;
    for (int i = 0; i < 4; ++i) total += (int){i};
    if (total != 6) return 3;
    int calls = 0;
    if (called_value(&calls, 11) != 11 || calls != 1) return 4;
    /* 取址和位置更新仍有源存储，不属于立即按值读取。 */
    int *address = &(int){5};
    *address += 3;
    if (*address != 8 || (((int){3}) += 2) != 5) return 5;
    return default_status();
}
