struct Grid { unsigned char lead; int cells[2][3]; };
union GridView { int cells[2][3]; unsigned char bytes[sizeof(int) * 6]; };
int main(void) {
    struct Grid grid = {1, {{2, 3, 4}, {5, 6, 7}}};
    int (*rows)[3] = grid.cells;
    int (*whole)[2][3] = &grid.cells;
    int *cell = rows[1];
    cell[2] = 70;
    if (grid.cells[1][2] != 70 || (*whole)[0][1] != 3) return 1;
    struct Grid replacement = {2, {{20, 30, 40}, {50, 60, 70}}};
    grid = replacement;
    if (cell[0] != 50 || rows[0][1] != 30) return 2;
    struct Grid grids[2] = {{1, {{1, 2, 3}, {4, 5, 6}}}, {2, {{7, 8, 9}, {10, 11, 12}}}};
    int *nested = &grids[1].cells[1][1];
    *nested = 99;
    if (grids[1].cells[1][1] != 99 || grids[0].cells[1][1] != 5) return 3;
    union GridView view = {.cells = {{1, 2, 3}, {4, 5, 6}}};
    int (*union_rows)[3] = view.cells;
    int (*union_whole)[2][3] = &view.cells;
    union_rows[1][2] = 60;
    if ((*union_whole)[1][2] != 60 || view.cells[0][2] != 3) return 4;
    return 0;
}
