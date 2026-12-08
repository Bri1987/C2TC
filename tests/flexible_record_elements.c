#include <stddef.h>
#include <stdlib.h>

struct Cell { int x, y; };
struct Table { size_t count; struct Cell cells[]; };
static int check(struct Cell value) { return value.x + value.y; }
int main(void) {
    struct Table *table = calloc(1, sizeof(*table) + 2 * sizeof(struct Cell));
    if (!table) return 1;
    table->count = 2;
    table->cells[0] = (struct Cell){3, 4};
    table->cells[1] = (struct Cell){7, 9};
    struct Cell copy = table->cells[1];
    int *alias = &table->cells[1].x;
    *alias = 11;
    if (check(copy) != 16 || table->cells[1].x != 11 || table->cells[1].y != 9) return 2;
    if (table->cells[0].x != 3 || table->cells[0].y != 4 || table->count != 2) return 3;
    free(table);
    return 0;
}
