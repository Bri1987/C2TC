#include <stddef.h>
#include <stdlib.h>
#include <string.h>
struct Packet { size_t length; int data[]; };
struct Cell { int x, y; };
struct Table { int length; struct Cell cells[]; };
struct Matrix { int length; int rows[][2]; };
static int header_length(struct Packet p) { return (int)p.length; }
int main(void) {
    size_t bytes = sizeof(struct Packet) + 3 * sizeof(int);
    struct Packet *p = calloc(1, bytes);
    p->length = 3;
    for (int i = 0; i < 3; ++i) p->data[i] = i + 10;
    int *alias = p->data;
    int (*whole)[] = &p->data;
    (*whole)[1] = 21;
    int (*sized)[3] = (int (*)[3])whole;
    (*sized)[2] = 12;
    if (alias[1] != 21 || p->data[2] != 12 || header_length(*p) != 3) return 1;
    struct Packet *q = malloc(bytes);
    memcpy(q, p, bytes);
    q->data[0] = 40;
    if (q->length != 3 || q->data[1] != 21 || p->data[0] != 10) return 2;
    int output[3] = {0};
    memcpy(output, q->data, sizeof(output));
    if (output[0] != 40 || output[1] != 21 || output[2] != 12) return 3;
    struct Table *table = calloc(1, sizeof(struct Table) + 2 * sizeof(struct Cell));
    table->length = 2;
    table->cells[1].x = 7;
    table->cells[1].y = 9;
    struct Cell *cell = &table->cells[1];
    if (cell->x != 7 || cell->y != 9) return 4;
    struct Matrix *matrix = calloc(1, sizeof(struct Matrix) + 2 * sizeof(int[2]));
    matrix->length = 2;
    matrix->rows[1][0] = 30;
    matrix->rows[1][1] = 40;
    if (matrix->rows[0][0] != 0 || matrix->rows[1][1] != 40) return 5;
    free(matrix);
    free(table);
    free(q);
    free(p);
    return 0;
}
