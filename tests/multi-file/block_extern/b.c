int advance(void);

int main(void) {
    extern int counter;
    int next = advance();
    return next != 41 || counter != 41;
}
