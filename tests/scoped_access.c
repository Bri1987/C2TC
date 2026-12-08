/* 覆盖块访问的标量、指针值、临时位置、字段、数组与结果交接。 */
struct Pair {
  int x, y;
};
struct Outer {
  struct Pair pair;
  int a[2];
  int *link;
};
enum E { E0, E1, E2 };
int native_assign(int b) {
  int a = 0;
  a = b + 3;
  return a;
}
int native_compound(int a) {
  a += 3;
  return a;
}
int value_assign(int b) {
  int a = 0;
  int *p = &a;
  a = b + 3;
  return *p;
}
int value_inc(int b) {
  int a = b;
  int *p = &a;
  int old = a++;
  return old + *p;
}
int *local_ptr_step(int *p, int n) {
  p += n;
  return p;
}
int ordinary_read(const int *p) { return *p; }
void ordinary_assign(int *p, int b) { *p = b + 3; }
int assign_result(int *p, int b) { return (*p = b + 3); }
void ordinary_add(int *p, int b) { *p += b; }
int ordinary_prefix(int *p) { return ++*p; }
int ordinary_postfix(int *p) { return (*p)++; }
void pointer_slot_assign(int **p, int *q) { *p = q; }
int *pointer_slot_assign_result(int **p, int *q) { return (*p = q); }
void pointer_slot_add(int **p, int n) { *p += n; }
int *pointer_slot_postfix(int **p) { return (*p)++; }
void double_pointer_assign(int **p, int b) { **p = b + 3; }
int indexed_read(int *p, int i) { return p[i]; }
void indexed_write(int *p, int i, int b) { p[i] = b; }
void indexed_update(int *p, int i, int b) { p[i] += b; }
int *pick(int *p) { return p; }
void temporary_deref_write(int *p, int b) { *pick(p) = b; }
int temporary_index_read(int *p, int i) { return pick(p)[i]; }
void temporary_index_write(int *p, int i, int b) { pick(p)[i] = b; }
void temporary_index_update(int *p, int i, int b) { pick(p)[i] += b; }
int side_effect_index_read(int *p, int *i) { return p[(*i)++]; }
void side_effect_index_write(int *p, int *i, int b) { p[(*i)++] = b; }
int native_array(int i) {
  int a[2] = {1, 2};
  a[i] = 7;
  return a[i];
}
int escaped_array(int i) {
  int a[2] = {1, 2};
  int *p = a;
  *p = 4;
  a[i] = 7;
  return a[i];
}
int array_object_read(int (*p)[2], int i) { return (*p)[i]; }
void array_object_write(int (*p)[2], int i, int b) { (*p)[i] = b; }
int direct_field_read(struct Pair *p) { return p->x; }
void direct_field_write(struct Pair *p, int b) { p->x = b; }
void direct_field_update(struct Pair *p, int b) { p->x += b; }
int nested_field_read(struct Outer *p) { return p->pair.x; }
void nested_field_write(struct Outer *p, int b) { p->pair.x = b; }
void nested_field_update(struct Outer *p, int b) { p->pair.x += b; }
int field_array_read(struct Outer *p, int i) { return p->a[i]; }
void field_array_write(struct Outer *p, int i, int b) { p->a[i] = b; }
void field_array_update(struct Outer *p, int i, int b) { p->a[i] += b; }
void field_pointer_slot_update(struct Outer *p, int n) { p->link += n; }
int field_pointer_read(struct Pair *p) {
  int *q = &p->x;
  return *q;
}
void field_pointer_write(struct Pair *p, int b) {
  int *q = &p->x;
  *q = b;
}
void volatile_increment(volatile int *p) { ++*p; }
int volatile_update(volatile int *p, int n) { return (*p += n); }
int volatile_postfix(volatile int *p) { return (*p)++; }
void enum_increment(enum E *p) { ++*p; }
void enum_compound(enum E *p) { *p += 1; }

static int *slot_compound_result(int **p, int n) { return (*p += n); }
static int source_flow(int *p) {
  for (int i = 0; i < 4; ++i) {
    if (i == 0)
      continue;
    *p += i;
    if (i == 2)
      break;
  }
  if (*p == 3)
    goto done;
  return -1;
done:
  return (*p += 3);
}
static void narrow_update(unsigned char *p) { *p += 10; }
static void bool_update(_Bool *p) { *p += 2; }
static void float_update(double *p) { *p *= 1.5; }
static struct Outer *pick_outer(struct Outer *p, int *calls) {
  ++*calls;
  return p;
}

int main(void) {
  if (native_assign(4) != 7 || native_compound(4) != 7 ||
      value_assign(4) != 7 || value_inc(4) != 9)
    return 1;
  int x = 10;
  ordinary_assign(&x, 4);
  if (ordinary_read(&x) != 7)
    return 2;
  if (assign_result(&x, 5) != 8)
    return 3;
  ordinary_add(&x, 2);
  if (ordinary_prefix(&x) != 11 || ordinary_postfix(&x) != 11 || x != 12)
    return 4;
  int a[3] = {10, 20, 30};
  int *q = a;
  pointer_slot_assign(&q, a + 1);
  if (*q != 20 || pointer_slot_assign_result(&q, a) != a)
    return 5;
  pointer_slot_add(&q, 1);
  if (*pointer_slot_postfix(&q) != 20 || *q != 30)
    return 6;
  double_pointer_assign(&q, 4);
  if (a[2] != 7)
    return 7;
  indexed_write(a, 1, 4);
  indexed_update(a, 1, 3);
  if (indexed_read(a, 1) != 7)
    return 8;
  temporary_deref_write(a, 5);
  if (temporary_index_read(a, 0) != 5)
    return 9;
  temporary_index_write(a, 1, 6);
  temporary_index_update(a, 1, 2);
  if (a[1] != 8)
    return 10;
  int i = 0;
  if (side_effect_index_read(a, &i) != 5 || i != 1)
    return 11;
  side_effect_index_write(a, &i, 9);
  if (i != 2 || a[1] != 9)
    return 12;
  if (native_array(1) != 7 || escaped_array(1) != 7)
    return 13;
  int row[2] = {1, 2};
  array_object_write(&row, 1, 4);
  if (array_object_read(&row, 1) != 4)
    return 14;
  struct Pair pair = {1, 2};
  direct_field_write(&pair, 5);
  direct_field_update(&pair, 2);
  if (direct_field_read(&pair) != 7)
    return 15;
  struct Outer outer = {{3, 4}, {5, 6}, a};
  nested_field_write(&outer, 7);
  nested_field_update(&outer, 2);
  if (nested_field_read(&outer) != 9)
    return 16;
  field_array_write(&outer, 1, 8);
  field_array_update(&outer, 1, 2);
  if (field_array_read(&outer, 1) != 10)
    return 17;
  field_pointer_slot_update(&outer, 1);
  if (*outer.link != 9)
    return 18;
  field_pointer_write(&pair, 12);
  if (field_pointer_read(&pair) != 12)
    return 19;
  volatile int vol = 0;
  volatile_increment(&vol);
  if (vol != 1)
    return 20;
  if (volatile_update(&vol, 2) != 3 || volatile_postfix(&vol) != 3 || vol != 4)
    return 28;
  int underlying = 8;
  volatile int *qualified = &underlying;
  if (volatile_postfix(qualified) != 8 || underlying != 9)
    return 29;
  qualified = &pair.x;
  if (volatile_postfix(qualified) != 12 || pair.x != 13)
    return 30;
  qualified = outer.a;
  if (volatile_postfix(qualified + 1) != 10 || outer.a[1] != 11)
    return 31;
  enum E e = E0;
  enum_increment(&e);
  enum_compound(&e);
  if (e != E2)
    return 21;
  if (*local_ptr_step(a, 2) != 7)
    return 22;
  int *pointer_array[2] = {a, a};
  int **pointer_elements = pointer_array;
  int *old_element = pointer_elements[0]++;
  int *new_element = (pointer_elements[1] += 2);
  if (old_element != a || pointer_elements[0] != a + 1 || new_element != a + 2)
    return 29;
  q = a;
  if (slot_compound_result(&q, 1) != a + 1 || q != a + 1)
    return 23;
  int flow = 0;
  if (source_flow(&flow) != 6 || flow != 6)
    return 24;
  unsigned char small = 250;
  narrow_update(&small);
  if (small != 4)
    return 25;
  _Bool truth = 0;
  bool_update(&truth);
  if (!truth)
    return 26;
  double fraction = 2.5;
  float_update(&fraction);
  if (fraction != 3.75)
    return 27;
  struct Outer rows[2] = {{{0, 0}, {1, 2}, 0}, {{0, 0}, {3, 4}, 0}};
  int calls = 0, r = 1, c = 0;
  int assigned = (pick_outer(rows, &calls)[r++].a[c++] = 19);
  if (assigned != 19 || calls != 1 || r != 2 || c != 1 ||
      rows[0].a[0] != 1 || rows[1].a[0] != 19)
    return 30;
  return 0;
}
