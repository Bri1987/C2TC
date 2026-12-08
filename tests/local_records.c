static int first(void) {
    enum LocalMode { LOW = 2, HIGH = 5 };
    struct Local;
    struct Local { int value; struct Local *next; int data[HIGH]; };
    struct Local tail = {7, 0, {1, 2}}, head = {3, &tail, {4, 5}};
    struct Local *p = &head;
    p->next->value += HIGH;
    int *element = &p->data[1];
    *element = 50;
    if (head.data[1] != 50 || tail.value != 12) return 1;
    struct Local copy = head;
    copy.data[0] = 40;
    if (head.data[0] != 4 || copy.data[0] != 40) return 2;
    return 0;
}
static int second(void) {
    struct Local { long value; double weight; } local = {9, 2.5};
    long *p = &local.value;
    *p = 90;
    {
        struct Local { char lead; int values[2]; } nested = {1, {2, 3}};
        nested.values[1] = 30;
        if (nested.values[1] != 30) return 3;
    }
    return local.value != 90 || local.weight != 2.5;
}
static int third(void) {
    typedef int Coordinate;
    typedef struct { Coordinate x; struct Inner { Coordinate y; } nested; } Alias;
    Alias value = {3, {4}};
    int *p = &value.nested.y;
    *p = 40;
    return value.x != 3 || value.nested.y != 40;
}
static int fourth(void) {
    typedef struct { long x; struct Inner { long z; } nested; } Alias;
    Alias value = {30, {50}};
    long *p = &value.nested.z;
    *p = 500;
    return value.x != 30 || value.nested.z != 500;
}
int main(void) { return first() || second() || third() || fourth(); }
