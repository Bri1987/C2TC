struct Grid { int cells[2][3]; };
static int read_cell(int index) {
    struct Grid grid = {{{1, 2, 3}, {4, 5, 6}}};
    return grid.cells[1][index];
}
int main(void) { return read_cell(3); }
