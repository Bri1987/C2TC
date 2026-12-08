#include "input.h"
struct GenericEnvelope { GenericRuleSource box; int marker; int values[3]; GenericRuleSource *link; };
struct GenericOuter { struct GenericEnvelope nested; int tag; };
struct GenericBatch { GenericRuleSource values[3]; int tag; };
struct GenericMatrix { struct GenericEnvelope values[2][2]; };
struct GenericBatch persistent_batch;
GenericRuleSource *persistent_alias = &persistent_batch.values[1];
GenericRuleSource *persistent_aliases[2] = {&persistent_batch.values[0], &persistent_batch.values[1]};
static struct GenericEnvelope persistent_envelope;
static int use_static_boxes(void) {
    static GenericRuleSource box;
    static struct GenericBatch batch;
    static GenericRuleSource *alias = &batch.values[2];
    int next = generic_rule_read(&box) + 1;
    generic_rule_set(&box, next);
    generic_rule_set(alias, next + 10);
    return generic_rule_read(&box) + generic_rule_read(&batch.values[2]);
}
static struct GenericEnvelope copy_envelope(struct GenericEnvelope input) {
    ++input.marker;
    return input;
}
typedef struct GenericEnvelope EnvelopeFunction(struct GenericEnvelope);
static int read_two_envelopes(const struct GenericEnvelope left,
                              const struct GenericEnvelope right) {
    return left.marker + right.marker;
}
static int owned_array_goto(GenericRuleSource *pointer) {
    int visits = 0;
again:;
    GenericRuleSource values[2] = {generic_rule_tracked_source(pointer)};
    if (++visits == 1) goto again;
    return generic_rule_read(&values[1]);
}
static int read_factory_count(void) { return generic_rule_factory_count(); }
static int unused_owned_argument(GenericRuleSource unused) {
    return read_factory_count();
}
static int unevaluated_owned_query(void) {
    return sizeof(generic_rule_tracked_source((GenericRuleSource *)0)) ==
           sizeof(GenericRuleSource);
}
int main(void) {
    if (!unevaluated_owned_query() || generic_rule_factory_count()) return 60;
    GenericRuleSource box;
    GenericRuleSource *pointer = &box;
    generic_rule_set(pointer, 4);
    int n = 7;
    int *p = &n;
    if (generic_rule_copy(*p) != 8 || n != 7) return 1;
    if (generic_rule_take(*p) != 7 || n != 7) return 2;
    /* 真左值借用改变原对象，结束后相同别名能立即读取。 */
    if (pointer->borrow != 5 || generic_rule_read(pointer) != 5) return 3;
    /* 真左值 take 移出整个目标，在原位置留下 default_value()。 */
    if (box.taken != 5 || generic_rule_read(pointer) != 0) return 4;
    generic_rule_set(pointer, 4);
    int next = generic_rule_read(pointer);
    if (generic_rule_method(pointer, next) != 8) return 5;
    if (generic_rule_read(pointer) != 8) return 6;
    GenericRuleSource result = generic_rule_owned(pointer, 2);
    if (generic_rule_read(&result) != 10 || generic_rule_read(pointer) != 10) return 7;
    /* 非 pointer 成员映射应直接采用标量结果，不能套旧 Rust .borrow()。 */
    if (pointer->value != 10) return 8;
    GenericRuleSource other;
    GenericRuleSource *other_pointer = &other;
    generic_rule_set(other_pointer, 5);
    if (generic_rule_nested(pointer, other_pointer, 2) != 17 || generic_rule_read(other_pointer) != 7) return 9;
    if (generic_rule_nested_void(pointer, other_pointer, 3) != 17 || generic_rule_read(other_pointer) != 10) return 10;
    generic_rule_void(pointer, 1);
    if (generic_rule_read(pointer) != 18) return 11;
    if (generic_rule_borrowed(generic_rule_owned_source(pointer), generic_rule_effect()) != 19) return 12;
    if (generic_rule_count() != 11 || generic_rule_read(pointer) != 18) return 13;
    if (generic_rule_raw_const(*p) != 7 || generic_rule_raw_mut(*p) != 8 || n != 7) return 14;
    if (generic_rule_short_and(pointer, other_pointer, 100) != 18 || generic_rule_read(other_pointer) != 10) return 15;
    if (generic_rule_short_or(pointer, other_pointer, 100) != 19 || generic_rule_read(other_pointer) != 10) return 16;
    if (generic_rule_conditional(pointer, other_pointer, 100) != 19 || generic_rule_read(other_pointer) != 10) return 17;
    if (generic_rule_consume(generic_rule_owned_source(pointer)) != 19 || generic_rule_read(pointer) != 19 || generic_rule_count() != 12) return 18;
    if (generic_rule_block(4) != 6) return 19;
    /* factory 完整 receiver：observe/consume 均恰好创建与析构一次。 */
    int status = generic_rule_factory_observe(other) != 10;
    int counts = generic_rule_factory_count();
    if (status || counts != 101) return 20;
    status = generic_rule_factory_consume(other) != 10;
    counts = generic_rule_factory_count();
    if (status || counts != 202) return 21;
    status = generic_rule_factory_nested_observe(pointer, other) != 29;
    counts = generic_rule_factory_count();
    if (status || counts != 303 || generic_rule_read(pointer) != 29) return 22;
    status = generic_rule_factory_nested_consume(pointer, other) != 39;
    counts = generic_rule_factory_count();
    if (status || counts != 404 || generic_rule_read(pointer) != 39) return 23;
    GenericRuleContainerSource container;
    GenericRuleContainerSource *container_pointer = &container;
    if (container_pointer->modify != 3 || container_pointer->modify != 6) return 24;
    if (generic_rule_direct_observe(pointer) != 39) return 25;
    if (pointer->taken_borrow != 39 || generic_rule_read(pointer) != 0 || box.taken_borrow != 0) return 26;
    /* 已迁 FieldPlace 也必须实际接入规则的 borrow/take，而不只支持 Ptr。 */
    struct GenericEnvelope envelope = {generic_rule_owned_source(pointer), 0};
    struct GenericEnvelope *envelope_pointer = &envelope;
    generic_rule_set(&envelope_pointer->box, 8);
    if (envelope_pointer->box.borrow != 9 || generic_rule_read(&envelope.box) != 9) return 27;
    if (envelope_pointer->box.taken != 9 || generic_rule_read(&envelope.box) != 0) return 28;
    generic_rule_set(&envelope.box, 12);
    if (envelope.box.taken_borrow != 12 || generic_rule_read(&envelope.box) != 0) return 29;
    /* 默认值、按值克隆、普通数组/裸指针成员和递归拥有型记录。 */
    struct GenericEnvelope zero;
    if (generic_rule_read(&zero.box) || zero.marker || zero.values[2] || zero.link) return 30;
    generic_rule_set(&zero.box, 20);
    zero.values[1] = 42;
    zero.link = pointer;
    struct GenericEnvelope copied = copy_envelope(zero);
    EnvelopeFunction *copy_callback = copy_envelope;
    struct GenericEnvelope through_callback = copy_callback(zero);
    if (read_two_envelopes(zero, zero)) return 62;
    if (through_callback.marker != 1 || through_callback.values[1] != 42 ||
        generic_rule_read(&through_callback.box) != 20) return 61;
    if (copied.marker != 1 || zero.marker || copied.values[1] != 42 || copied.link != pointer) return 31;
    generic_rule_set(&copied.box, 50);
    if (generic_rule_read(&zero.box) != 20 || generic_rule_read(&copied.box) != 50) return 32;
    struct GenericOuter outer;
    outer.nested = copied;
    struct GenericOuter outer_copy = outer;
    generic_rule_set(&outer_copy.nested.box, 70);
    if (generic_rule_read(&outer.nested.box) != 50 || generic_rule_read(&outer_copy.nested.box) != 70) return 33;
    int before = generic_rule_factory_count();
    {
        struct GenericEnvelope tracked = {generic_rule_tracked_source(pointer), 0};
        if (generic_rule_read(&tracked.box)) return 34;
    }
    if (generic_rule_factory_count() != before + 101) return 35;
    /* 拥有型数组逐元素默认/克隆，退化和整数组指针都指向同一容器。 */
    struct GenericBatch batch;
    generic_rule_set(&batch.values[1], 21);
    GenericRuleSource *decayed = batch.values;
    GenericRuleSource (*whole)[3] = &batch.values;
    if (generic_rule_read(decayed + 1) != 21 || generic_rule_read(&(*whole)[1]) != 21) return 36;
    struct GenericBatch batch_copy = batch;
    generic_rule_set(&batch_copy.values[1], 33);
    if (generic_rule_read(&batch.values[1]) != 21 || generic_rule_read(&batch_copy.values[1]) != 33) return 37;
    struct GenericEnvelope envelopes[2] = {copy_envelope(zero)};
    if (generic_rule_read(&envelopes[0].box) != 20 || generic_rule_read(&envelopes[1].box)) return 38;
    struct GenericMatrix matrix;
    matrix.values[1][0] = copied;
    struct GenericMatrix matrix_copy = matrix;
    generic_rule_set(&matrix_copy.values[1][0].box, 80);
    if (generic_rule_read(&matrix.values[1][0].box) != 50 || generic_rule_read(&matrix_copy.values[1][0].box) != 80) return 39;
    before = generic_rule_factory_count();
    {
        GenericRuleSource tracked[2] = {generic_rule_tracked_source(pointer)};
        if (generic_rule_read(&tracked[1])) return 40;
    }
    if (generic_rule_factory_count() != before + 101) return 41;
    before = generic_rule_factory_count();
    if (owned_array_goto(pointer) || generic_rule_factory_count() != before + 202) return 42;
    if (generic_rule_read(persistent_alias) || generic_rule_read(&persistent_envelope.box)) return 43;
    generic_rule_set(persistent_alias, 90);
    persistent_envelope = copied;
    if (generic_rule_read(&persistent_batch.values[1]) != 90 || generic_rule_read(persistent_aliases[1]) != 90 || generic_rule_read(&persistent_envelope.box) != 50) return 44;
    if (use_static_boxes() != 12 || use_static_boxes() != 14) return 45;
    /* 标量结果内的映射仍可能持有拥有型 receiver，保留其完整清理域。 */
    before = generic_rule_factory_count();
    int expected = generic_rule_read(other_pointer);
    int choose = n == 7;
    int observed = choose ? generic_rule_factory_observe(other) : -1;
    if (observed != expected || generic_rule_factory_count() != before + 101) return 43;
    before = generic_rule_factory_count();
    (void)generic_rule_factory_observe(other);
    if (generic_rule_factory_count() != before + 101) return 44;
    /* 原生循环的 continue/break 仍须逐轮析构拥有型局部对象。 */
    before = generic_rule_factory_count();
    for (int iteration = 0; iteration < 3; ++iteration) {
        if (generic_rule_factory_count() != before + 101 * iteration) return 45;
        GenericRuleSource tracked = generic_rule_tracked_source(pointer);
        if (iteration == 1) continue;
    }
    if (generic_rule_factory_count() != before + 303) return 46;
    before = generic_rule_factory_count();
    for (int stopped = 0; stopped < 3; ++stopped) {
        GenericRuleSource tracked = generic_rule_tracked_source(pointer);
        if (stopped == 1) break;
    }
    if (generic_rule_factory_count() != before + 202) return 47;
    int iteration = 0;
    before = generic_rule_factory_count();
    while (iteration < 3) {
        GenericRuleSource tracked = generic_rule_tracked_source(pointer);
        ++iteration;
        if (iteration == 2) continue;
    }
    if (generic_rule_factory_count() != before + 303) return 48;
    iteration = 0;
    before = generic_rule_factory_count();
    do {
        GenericRuleSource tracked = generic_rule_tracked_source(pointer);
        ++iteration;
        if (iteration == 2) continue;
    } while (iteration < 3);
    if (generic_rule_factory_count() != before + 303) return 49;
    /* 先调用读取计数，再析构未使用的拥有型形参；直接 return 会颠倒顺序。 */
    before = generic_rule_factory_count();
    int returned_count = unused_owned_argument(generic_rule_tracked_source(pointer));
    if (returned_count != before + 100 || generic_rule_factory_count() != before + 101) return 50;
    /* 变参规则在语句/有值位置均只求值一次，包的借用只覆盖当前调用。 */
    int base = 3;
    generic_rule_variadic(base++, 4, 5);
    if (base != 4 || generic_rule_variadic(2, 3, 4) != 9) return 51;
    int packed = (generic_rule_variadic(1, 2), generic_rule_variadic(4, 5));
    if (packed != 9) return 52;
    persistent_envelope.box = generic_rule_tracked_source(pointer);
    generic_rule_expect_exit(generic_rule_factory_count() % 100 + 1);
    return 0;
}
