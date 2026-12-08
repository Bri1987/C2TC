static int select_value(int flag, int left, int right) {
    return flag ? left : right;
}
static int add(int left, int right) { return left + right; }
typedef void Action(void);
static int void_calls;
static void count_void(void) { ++void_calls; }
static void forward_void(void) { return count_void(); }
static int unary(int x, unsigned int bits) {
    return -x != -7 || +x != 7 || ~bits != 0xffffff0fU ||
           (!x) != 0 || (!0) != 1;
}
static int short_circuit(int zero, int one) {
    return (zero && (1 / zero)) || !(one || (1 / zero));
}
int main(void) {
    int value = 3;
    if (add(value, value) != 6) return 1;
    int flag = value > 0;
    int selected = flag ? (value = 5) : (value = 9);
    int called = flag ? add(selected, selected) : add(0, 0);
    int sequenced = (value = 2, value += 3, value);
    (void)(value += 1);
    if (selected != 5 || called != 10 || sequenced != 5 || value != 6) return 2;
    Action *action = forward_void;
    (action(), flag ? count_void() : (void)0);
    if (void_calls != 2) return 3;
    return select_value(1, 5, 9) != 5 || select_value(0, 5, 9) != 9 ||
           unary(7, 0xf0U) || short_circuit(0, 1);
}
