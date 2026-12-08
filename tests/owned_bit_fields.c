struct Control {
    unsigned mode : 3;
    signed delta : 4;
    int *payload;
};

static int update(struct Control *control, unsigned next) {
    unsigned previous = control->mode++;
    unsigned narrowed = (control->mode = next);
    control->mode |= 4;
    int updated = ++control->delta;
    return previous == 6 && narrowed == 2 && control->mode == 6 &&
           updated == -6 && control->delta == -6;
}

struct Native { unsigned count : 3; };
static unsigned native_update(struct Native *value) {
    value->count += 3;
    return value->count++;
}

int main(void) {
    int payload = 42;
    struct Control control = {6, -7, &payload};
    if (!update(&control, 10) || *control.payload != 42)
        return 1;
    struct Control copy = control;
    copy.mode = 1;
    if (control.mode != 6 || copy.mode != 1 || copy.delta != -6)
        return 2;
    struct Native native = {6};
    return native_update(&native) != 1 || native.count != 2;
}
