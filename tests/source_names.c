/* Preserve source names while keeping distinct field helpers and boxed inputs. */
struct Ticket { int count; int c2tc_counter; };
struct Counter { int count; };
union Number { int integer; double floating; };
enum Mode { READY, DONE };
typedef struct { int total; } Alias;
/* Source types and fields cannot hide methods generated for checked records. */
struct record { int *pointer; int c2tc_encode_object, c2tc_decode_object; };
typedef int byte_repr;
struct Status { int code; };
static int Status = 3;

static int advance(int value) {
    int *p = &value;
    *p += 2;
    return value;
}
static void bump_ticket(struct Ticket *ticket) { ticket->count += 2; }
static void bump_counter(struct Counter *counter) { counter->count += 3; }
/* Runtime entry names must not capture ordinary source functions. */
int c2tc_missing_return(int value) { return value + 5; }
int c2tc_checked_offset(int value) { return value + 6; }
int c2tc_value_write(int value) { return value + 7; }
static int c2tc_value_postfix_inc_owned(int value) { return value + 8; }
static int c2tc_store(int value) { return value + 1; }
static int c2tc_field_write(int value) { return value + 4; }
static int c2tc_value_ptr_read_at_owned(int value) { return value + 2; }
static int C2TC_WRITE_VALUE_FIELD_OWNED(int value) { return value + 3; }

int main(void) {
    struct Ticket ticket = { 1, 8 };
    struct Counter counter = { 2 };
    union Number number = { .integer = 4 };
    enum Mode mode = READY;
    Alias alias = { 6 };
    const Alias frozen = { 10 };
    int C2TC_score = 3, c2tc_score = 4, rustls_score = 5;
    int x = 7;
    struct record methods = {&x, 2, 3};
    byte_repr size = 4;
    struct Status status = {Status};
    struct Ticket Ticket = {4, 5};
    { int x = 9; if (x != 9) return 1; }
    bump_ticket(&ticket);
    bump_counter(&counter);
    return ticket.count != 3 || ticket.c2tc_counter != 8 || counter.count != 5
        || number.integer != 4 || mode != READY || alias.total != 6 || frozen.total != 10
        || advance(x) != 9 || x != 7
        || *methods.pointer != 7 || methods.c2tc_encode_object != 2
        || methods.c2tc_decode_object != 3 || size != 4
        || status.code != 3 || Ticket.count != 4
        || c2tc_missing_return(7) != 12 || c2tc_checked_offset(7) != 13
        || c2tc_value_write(7) != 14 || c2tc_value_postfix_inc_owned(7) != 15
        || c2tc_store(7) != 8 || c2tc_value_ptr_read_at_owned(7) != 9
        || c2tc_field_write(7) != 11
        || C2TC_WRITE_VALUE_FIELD_OWNED(7) != 10
        || C2TC_score != 3 || c2tc_score != 4 || rustls_score != 5;
}
