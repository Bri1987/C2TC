struct Item { int x, y; };
struct Link { int *pointer; int count; };

static struct Item *select_item(struct Item *p, int *calls) {
    ++*calls;
    return p;
}
static struct Link make_link(int *p, int count) {
    struct Link result = {p, count};
    return result;
}
int main(void) {
    struct Item item = {1, 2};
    {
        int calls = 0;
        struct Item *p = &item;
        int *field = &p->y;
        *field = 5;
        int *other = &select_item(p, &calls)->x;
        *other = 7;
        if (calls != 1 || item.x != 7 || item.y != 5) return 1;
    }
    int value = ({ int *temporary = &item.x; *temporary; });
    int count = make_link(&item.y, 3).count;
    if (value != 7 || count != 3) return 2;
    for (int choose = 0; choose != 2; ++choose) {
        struct Link selected = choose ? make_link(&item.x, 7) : make_link(&item.y, 5);
        int calls = 0;
        int *pointer = (++calls, choose ? &item.x : &item.y);
        if (calls != 1 || *pointer != selected.count ||
            *selected.pointer != selected.count) return 3;
    }
    struct Link last = (make_link(&item.x, 4), make_link(&item.y, 5));
    if (*last.pointer != last.count) return 4;
    return item.x != 7 || item.y != 5;
}
