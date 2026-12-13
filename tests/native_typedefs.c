typedef int Count;
typedef Count Total;
typedef unsigned Counter;
typedef unsigned long Wide __attribute__((mode(TI)));
typedef unsigned Narrow __attribute__((mode(HI))), *CounterPtr;
typedef const Count ReadOnly;
typedef int Row[2];
typedef Row Matrix[2];
typedef int *Slot;
typedef const int *Reader;
typedef int (*Operation)(int);
typedef int Function(int);
typedef Function *FunctionPtr;
typedef struct Pair Pair;
struct Pair { Count first; Slot slot; };
typedef Pair PairArray[1];
typedef Slot Slots[2];

static Count twice(Count value) { return value * 2; }

static int local_alias(void) {
    typedef int Local;
    typedef unsigned Value;
    Local value = 3;
    Local *alias = &value;
    *alias += 2;
    Local before = (*alias)++;
    typedef struct { Local member; } Record;
    Record record = {4};
    Record *pointer = &record;
    pointer->member += 3;
    Value count = 0;
    ++count;
    return value != 6 || before != 5 || record.member != 7 || count != 1;
}

int main(void) {
    Total value = 4;
    Slot slot = &value;
    Reader reader = slot;
    *slot += 1;
    ReadOnly limit = 5;
    Counter count = 0;
    ++count;
    Row row = {1, 2};
    Matrix matrix = {{3, 4}, {5, 6}};
    Row *second = &matrix[1];
    (*second)[0] = 9;
    Operation operation = twice;
    FunctionPtr other = twice;
    Pair pair = {2, slot};
    PairArray pairs = {pair};
    Slots slots = {slot, pair.slot};
    if (pairs[0].first != 2 || *pairs[0].slot != 5 || *slots[1] != 5) return 5;
    if (value != limit || *reader != 5 || count != 1) return 1;
    if (row[1] != 2 || matrix[1][0] != 9 || (*second)[1] != 6) return 2;
    if (operation(3) != 6 || other(4) != 8 || pair.first != 2 || *pair.slot != 5) return 3;
#ifdef __SIZEOF_INT128__
    __int128_t signed_wide = (__int128_t)1 << 100;
    if (((__uint128_t)signed_wide >> 100) != 1) return 6;
#endif
    Wide wide = ((Wide)1 << 100) | 7;
    Narrow narrow = (Narrow)65537u;
    CounterPtr counter = &count;
    if (sizeof(Wide) != 16 || wide >> 100 != 1 || (unsigned)wide != 7 ||
        sizeof(Narrow) != 2 || narrow != 1 || *counter != 1) return 4;
    return local_alias();
}
