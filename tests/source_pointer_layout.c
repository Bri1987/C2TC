#include <stddef.h>

struct Slots { int *array[2], *p, *q, *r, *tail; };
struct Record { int value; int *pointer; };
struct Nested { struct Record rows[2]; int *tail; };

static void *identity(void *pointer) { return pointer; }

int main(void) {
    int value = 7;
    struct Slots slots = {{&value, &value}, 0, 0, 0, &value};
    int **second = &slots.array[1];
    int **tail = &slots.tail;
    /* These C locations differ even if target Ptr happens to occupy 40 bytes. */
    if (second == tail || identity(second) == identity(tail)) return 1;
    if (second - slots.array != 1 || second != slots.array + 1) return 2;
    void **erased_slots = identity(slots.array);
    if (identity(erased_slots + 1) != identity(second)) return 3;
    if (identity(erased_slots + 1) == identity(tail)) return 4;
    void **tail_view = identity(tail);
    int **tail_again = (int **)tail_view;
    if (tail_again - tail != 0 || (tail_again + 1) - tail != 1) return 13;
    int **end_again = identity(tail_view + 1);
    if (end_again - tail != 1 || end_again != tail + 1) return 14;

    struct Record records[2] = {{1, &value}, {2, &value}};
    if (identity(&records[1]) != identity(records + 1)) return 5;
    if (identity(&records[1]) != identity(&records[1].value)) return 6;
    if ((records + 2) - records != 2) return 7;
    struct Nested nested = {{{3, &value}, {4, &value}}, &value};
    if (identity(&nested.rows[1]) != identity(&nested.rows[1].value)) return 8;
    if (identity(&nested.rows[1].pointer) == identity(&nested.tail)) return 9;

    int *matrix[2][5] = {{&value, 0, 0, 0, 0}, {0, &value, 0, 0, 0}};
    int *(*row)[5] = matrix + 1;
    if (identity(row) != identity(&matrix[1][0])) return 10;
    if (identity((*row) + 1) != identity(&matrix[1][1])) return 11;
    if (row - matrix != 1 || **((*row) + 1) != 7) return 12;
    /* Both row types become FixedArray<Ptr<int>>; their C widths still differ. */
    int *short_matrix[2][2] = {{&value, 0}, {0, &value}};
    int *(*short_row)[2] = identity(short_matrix + 1);
    if (identity(short_row) != identity(&short_matrix[1][0])) return 15;
    if (identity((*short_row) + 1) != identity(&short_matrix[1][1])) return 16;
    return 0;
}
