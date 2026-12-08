typedef unsigned char Count;
enum Level { LOW = 1, HIGH = 7 };

int Value(int n);
int Value(int n) { return n > 0 ? Value(n - 1) + 1 : 0; }

int main(void) {
    Count small = 250, other = 2;
    Count old = small++;
    small += 20;
    _Bool b = 5;
    _Bool before = b--;
    enum Level e = LOW;
    enum Level saved = e++;
    enum { FIRST = 2, LAST = 3 } local = FIRST;
    ++local;
    double fraction = 2.25;
    short x = (short)_Generic(0, int: fraction, default: 0.0);
    int y = _Generic(0, int: (other += 1), default: 0);
    return old != 250 || small != 15 || !before || b || e != 2 ||
           saved != LOW || local != LAST || x != 2 || y != 3 ||
           other != 3 || Value(3) != 3;
}
