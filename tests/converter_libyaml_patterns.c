enum EventKind { EVENT_OTHER, EVENT_SCALAR };

struct Cursor {
    unsigned char *next;
};

#define MOVE(cursor, length) ((cursor).next += (length))
#define COPY(dst, src) (*(src) < 128 ? (*(dst) = *(src)) : 0)
#define COPY_TWICE(dst, src) ((*(src) < 128) ? (*(dst) = *(src), *(dst) = *(src)) : 0)

int main(void)
{
    struct { enum EventKind kind; } context = {EVENT_OTHER};
    (&context)->kind = EVENT_SCALAR;

    switch (context.kind) {
    case EVENT_SCALAR:
        break;
    default:
        return 1;
    }

    unsigned char bytes[] = {65, 66, 67};
    struct Cursor cursor = {bytes};
    if (*MOVE(cursor, 1) != 66)
        return 2;
    int steps = 0;
    MOVE(cursor, (++steps, 1));
    if (steps != 1)
        return 3;

    unsigned char result = 0;
    unsigned char *dst = &result;
    COPY(dst, cursor.next);
    if (result != 67)
        return 4;
    COPY_TWICE(dst, bytes);
    if (result != 65)
        return 5;
    (int)(*dst = 66);
    return result != 66;
}
