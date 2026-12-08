struct Node { int value; struct Node *next; };
static struct Node self = {5, &self};
static struct Node second;
static struct Node first = {7, &second};
static struct Node second = {9, &first};
static int values[2][3] = {{1, 2, 3}, {4, 5, 6}};
static int (*rows)[3] = values;
static int *cell = &values[1][1];
static int *local(void) { static int count = 5; return &count; }
int main(void) {
    if (self.next != &self || self.next->value != 5) return 1;
    if (second.next->next != &second || first.next->value != 9) return 2;
    second.value = 90;
    if (first.next->value != 90) return 3;
    *cell = 50;
    if (rows[1][1] != 50) return 4;
    int *a = local(), *b = local();
    ++*a;
    return a != b || *b != 6;
}
