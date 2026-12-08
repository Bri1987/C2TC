struct Pair { int x; int y; };
struct Link { int *value; };
static int *number = &(int){3};
static int *array = (int[]){4, 5, 6};
static struct Pair *pair = &(struct Pair){7, 8};
static struct Pair value = (struct Pair){9, 10};
static struct Link *nested = &(struct Link){&(int){14}};
int *get_number(void) { return number; }
int main(void) {
    int *alias = get_number();
    *number += 4;
    pair->y = 20;
    array[2] += *number;
    if (*alias != 7 || pair->x != 7 || pair->y != 20 || array[2] != 13) return 1;
    *nested->value += 1;
    return value.x != 9 || value.y != 10 || *nested->value != 15;
}
