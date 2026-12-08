struct Grid { int cells[2][3]; };
struct Cube { int cells[2][2][3]; };
struct Owner { struct Grid grid; int *pointer; };
static int sum(void) {
    struct Grid grid = {{{1, 2, 3}, {4, 5, 6}}};
    return grid.cells[0][1] + grid.cells[1][2];
}
static int updates(void) {
    struct Grid grid = {{{1, 2, 3}, {4, 5, 6}}};
    int row = 0, column = 1;
    int old = grid.cells[row++][column++]++;
    grid.cells[1][0] = 9;
    grid.cells[1][1] += 2;
    return old + grid.cells[0][1] + grid.cells[1][0] + grid.cells[1][1] + row + column;
}
static int same_index(void) {
    struct Grid grid = {{{1, 2, 3}, {4, 5, 6}}};
    int selected = grid.cells[grid.cells[0][0]++][1];
    return selected + grid.cells[0][0];
}
static int owner_fields(void) {
    int number = 8;
    struct Owner owners[2] = {{{{{1, 2, 3}, {4, 5, 6}}}, &number}, {{{{7, 8, 9}, {10, 11, 12}}}, &number}};
    int owner = 0;
    int first = owners[owner++].grid.cells[0][1];
    if (owner != 1 || first != 2) return -1;
    owners[0].grid.cells[1][1] += 10;
    return owners[0].grid.cells[1][1] + owners[1].grid.cells[0][2] + *owners[1].pointer;
}
static int deep(void) {
    struct Cube cube = {{{{1, 2, 3}, {4, 5, 6}}, {{7, 8, 9}, {10, 11, 12}}}};
    cube.cells[1][1][2] = 20;
    return cube.cells[1][1][2] + cube.cells[0][1][0];
}
int main(void) {
    if (sum() != 8 || updates() != 24 || same_index() != 7) return 1;
    if (owner_fields() != 32 || deep() != 24) return 2;
    return 0;
}
