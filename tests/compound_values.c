struct Pair { int x; int y; };
struct Link { int *value; struct Pair pair; };
static int sum(const int *p) { return p[0] + p[1]; }
int main(void) {
    int count = 0;
    struct Pair *p = &(struct Pair){++count, 4};
    int *q = &(int){5};
    int *a = (int[]){1, 2, 3};
    *q += 2;
    p->x += a[2];
    if (p->x != 4 || p->y != 4 || *q != 7 || count != 1) return 1;
    a[1] = 12;
    if (sum(a) != 13 || sum((int[]){6, 7}) != 13) return 2;
    struct Pair copy = (struct Pair){p->x, *q};
    if (copy.x != 4 || copy.y != 7 || ((struct Pair){8, 9}).y != 9) return 3;
    struct Link *link = &(struct Link){&(int){11}, (struct Pair){12, 13}};
    *link->value = 22;
    if (*link->value != 22 || link->pair.y != 13) return 4;
    if (((struct { int value; }){14}).value != 14) return 5;
    struct Pair *designated = &(struct Pair){.y = ++count};
    if (designated->x != 0 || designated->y != 2 || count != 2) return 6;
    int (*rows)[2] = (int[][2]){{1, 2}, {3, 4}};
    rows[1][0] = 30;
    if (rows[0][1] != 2 || rows[1][0] != 30) return 7;
    int (*whole)[3] = &(int[]){4, 5, 6};
    if ((*whole)[2] != 6 || (((int){3}) += 2) != 5) return 8;
    char *text = (char[]){"hi"};
    text[0] = 'H';
    if (text[0] != 'H' || text[1] != 'i' || text[2] != 0) return 9;
    int expression = ({ int *inner = (int[]){2, 5}; inner[0] + inner[1]; });
    return expression != 7;
}
