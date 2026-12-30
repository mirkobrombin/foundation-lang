#include <stdint.h>
#include <stdio.h>

#define HIDDEN __attribute__((noinline)) static

struct item {
    uint8_t byte;
    uint16_t half;
    uint32_t word;
    uint64_t whole;
    int8_t small;
    int16_t less;
    int32_t number;
    int64_t large;
    struct item *next;
};

/* A bit of a field needs no register, wherever it lies. */
#define MASKS(name, field, mask)                                                                   \
    HIDDEN int name(const struct item *item) { return item->field & (mask) ? 3 : 8; }
MASKS(byteLow, byte, 1) MASKS(byteTop, byte, 0x80) MASKS(halfTop, half, 0x4000) MASKS(halfBoth, half, 0x180)
MASKS(wordLow, word, 0x10) MASKS(wordTop, word, 0x40000000) MASKS(wordMost, word, 0x12345678) MASKS(wordThird, word, 0xff0000)
MASKS(wholeLast, whole, 0x8000000000000000) MASKS(wholeHigh, whole, 0x300000000) MASKS(wholeMost, whole, 0xffffffff)
MASKS(smallSign, small, -128) MASKS(smallWide, small, 0x300) MASKS(lessWide, less, 0x10000) MASKS(lessLow, less, 0x2)
MASKS(numberSign, number, INT32_MIN) MASKS(largeSign, large, INT64_MIN) MASKS(largeWide, large, 0x7fffffffffff)

/* The memory can change between the load and the test. */
HIDDEN int late(struct item *item, struct item *other) {
    const unsigned flags = item->word;
    other->word = 0;
    return flags & 4 ? 1 : 2;
}

HIDDEN int indexed(const uint32_t *flags, long i, int j) { return (flags[i] & 0x100 ? 1 : 0) + (flags[j + 1] & 1 ? 2 : 0); }

/* A count that reaches zero, or goes below. */
HIDDEN int drop(struct item *item) {
    if (--item->number == 0) return 1;
    return 0;
}
HIDDEN int dropLarge(struct item *item) {
    item->large--;
    if (item->large < 0) return 5;
    return 6;
}
HIDDEN int dropWord(struct item *item, uint32_t by) {
    item->word -= by;
    return item->word ? 2 : 4;
}
HIDDEN int raise(struct item *item) {
    item->number += 7;
    if (item->number >= 0) item->half++;
    return item->number > 0 ? 1 : 2;
}
HIDDEN int masked(struct item *item, uint64_t mask) {
    item->whole &= mask;
    if (item->whole == 0) return 9;
    return 1;
}
HIDDEN int sign(struct item *item, int by) {
    item->number += by;
    if (item->number < 0) return -1;
    return 1;
}
HIDDEN int later(struct item *item) {
    const int before = item->number--;
    return before > 0 ? 4 : item->number;
}
HIDDEN int byteCount(struct item *item) {
    if (--item->byte == 0) return 3;
    return item->byte;
}

/* The counter of a short loop is an int here, and its rounds are few. */
HIDDEN uint32_t spread(const uint32_t table[8][4], uint64_t word) {
    uint32_t found = table[0][word & 3];
    for (int k = 1; k < 8; k++) found ^= table[k][(word >> (k << 3)) & 3];
    return found;
}
HIDDEN uint32_t third(const uint32_t *values) {
    uint32_t found = 0;
    for (unsigned k = 2; k <= 11; k += 3) found = found * 9 + values[k];
    return found;
}
HIDDEN int below(const int *values) {
    int found = 0;
    for (int k = -4; k < 2; k++) found = found * 3 + (values[k + 4] & 63) * k;
    return found;
}

int main(void) {
    const uint64_t patterns[] = {0, 1, 0x80, 0x4000, 0x180, 0x10, 0x40000000, 0x80000000, 0x8000000000000000, 0x300000000, 0xffffffffffffffff, 0x10000, 0xff0000, 2};
    for (unsigned i = 0; i < sizeof patterns / sizeof *patterns; i++) {
        const uint64_t p = patterns[i];
        struct item a = {(uint8_t)p, (uint16_t)p, (uint32_t)p, p, (int8_t)p, (int16_t)p, (int32_t)p, (int64_t)p, 0}, b = a;
#define SHOW(name) printf("%d", name(&a));
        SHOW(byteLow) SHOW(byteTop) SHOW(halfTop) SHOW(halfBoth) SHOW(wordLow) SHOW(wordTop) SHOW(wordMost) SHOW(wordThird)
        SHOW(wholeLast) SHOW(wholeHigh) SHOW(wholeMost) SHOW(smallSign) SHOW(smallWide) SHOW(lessWide) SHOW(lessLow)
        SHOW(numberSign) SHOW(largeSign) SHOW(largeWide)
        printf(" %d %d", late(&b, &b), late(&a, &b));
        a.number = (int)i - 6;
        a.large = (int)i / 4;
        for (int k = 0; k < 3; k++) printf(" %d %d %d %d", drop(&a), dropLarge(&a), raise(&a), byteCount(&a));
        printf(" %d %d %d %d", dropWord(&a, (uint32_t)p), dropWord(&a, 1), masked(&a, 0x8000000000000001), masked(&a, 1));
        printf(" %d %d %d %d", sign(&a, -20), sign(&a, 25), later(&a), later(&a));
        printf(" %u %u %u %llu %d %lld\n", a.byte, a.half, a.word, (unsigned long long)a.whole, a.number, (long long)a.large);
    }
    uint32_t table[8][4], flags[] = {0x100, 1, 0x101, 0, 0xfffffeff};
    for (unsigned i = 0; i < 32; i++) table[i / 4][i % 4] = i * 2654435761u;
    for (uint64_t word = 1; word < 1000000000000000000u; word *= 37) printf("%x ", spread((const uint32_t(*)[4])table, word));
    printf("%x %d", third(&table[0][0]), below((const int *)&table[2][1]));
    for (int i = 0; i < 4; i++) printf(" %d", indexed(flags, i, i));
    puts("");
    return 0;
}
