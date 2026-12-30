#include <stdint.h>
#include <stdio.h>

typedef unsigned __int128 wide;
typedef __int128 whole;

#define HIDDEN __attribute__((noinline)) static

static void show(const char *name, wide value) {
    printf("%s %016llx%016llx\n", name, (unsigned long long)(value >> 64), (unsigned long long)value);
}

#define SHIFTS(count)                                                                              \
    HIDDEN wide up##count(wide value) { return value << count; }                                   \
    HIDDEN wide down##count(wide value) { return value >> count; }                                 \
    HIDDEN whole kept##count(whole value) { return value >> count; }
SHIFTS(0) SHIFTS(1) SHIFTS(31) SHIFTS(32) SHIFTS(63) SHIFTS(64) SHIFTS(65) SHIFTS(100) SHIFTS(127)

HIDDEN uint64_t high(uint64_t a, uint64_t b, uint64_t *low) {
    const wide product = (wide)a * b;
    *low = (uint64_t)product;
    return (uint64_t)(product >> 64);
}

HIDDEN uint64_t more(uint64_t a, uint32_t b, uint64_t c, uint32_t *low) {
    wide sum = (wide)a * c;
    sum += ((wide)b * c) >> 32;
    *low = (uint32_t)((sum >> 32) & 0xffffffff);
    return (uint64_t)(sum >> 64);
}

HIDDEN wide join(wide a, wide b, int kind) {
    wide found = a;
    if (kind == 0) found = a + b;
    if (kind == 1) found = a - b;
    if (kind == 2) found = a * b;
    if (kind == 3) found = a & b;
    if (kind == 4) found = a | b;
    if (kind == 5) found = a ^ b;
    if (kind == 6) found = b ? a / b : 1;
    if (kind == 7) found = b ? a % b : 2;
    if (kind == 8) found = a << (b & 127);
    if (kind == 9) found = a >> (b & 127);
    if (kind == 10) found = (wide)((whole)a >> (b & 127));
    if (kind == 11) found = a - 1;
    if (kind == 12) found = 5 - a;
    if (kind == 13) found = a * 0xffffffffffffffffull;
    if (kind == 14) found = a + ((wide)7 << 90);
    if (kind == 15) found = ~a;
    if (kind == 16) found = -a;
    return found;
}

HIDDEN unsigned order(whole a, whole b) {
    const wide c = (wide)a, d = (wide)b;
    return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 | (a == b) << 4 | (a != b) << 5 |
           (c < d) << 6 | (c <= d) << 7 | (c > d) << 8 | (c >= d) << 9 | (a == 0) << 10 | (a < 0) << 11;
}

HIDDEN wide around(wide value, int rounds) {
    wide sum = 1;
    for (int i = 0; i < rounds; i++) {
        sum = sum * value + (unsigned)i;
        if (sum & 1) sum ^= value;
    }
    return sum;
}

struct both {
    int before;
    wide value;
    int behind;
};

HIDDEN void change(struct both *place, whole by) {
    place->value += (wide)by;
    place->before++;
    place->behind--;
}

HIDDEN wide seventh(int a, int b, int c, int d, int e, wide f, wide g) { return f * 3 + g + a + b + c + d + e; }

HIDDEN whole narrow(signed char a, short b, int c, long d) { return (whole)a + b + c + (whole)d * 8; }

int main(void) {
    const uint64_t words[] = {0, 1, 2, 0x7fffffffffffffff, 0x8000000000000000, 0xffffffffffffffff, 0x123456789abcdef0};
    const int count = sizeof words / sizeof *words;
    wide all = 0;
    for (int i = 0; i < count; i++)
        for (int j = 0; j < count; j++) {
            const wide a = (wide)words[i] << 64 | words[j];
#define SHOW(count) show("up" #count, up##count(a)), show("down" #count, down##count(a)), show("kept" #count, (wide)kept##count((whole)a));
            SHOW(0) SHOW(1) SHOW(31) SHOW(32) SHOW(63) SHOW(64) SHOW(65) SHOW(100) SHOW(127)
            uint64_t low;
            uint32_t part;
            const uint64_t first = high(words[i], words[j], &low);
            const uint64_t second = more(words[i], (uint32_t)words[j], words[j] | 1, &part);
            printf("%llx %llx %llx %x\n", (unsigned long long)first, (unsigned long long)low, (unsigned long long)second, part);
            for (int k = 0; k < count; k++) {
                const wide b = (wide)words[k] << 64 | words[(j + k) % count];
                printf("%x", order((whole)a, (whole)b));
                for (int kind = 0; kind < 17; kind++) all = all * 31 + join(a, b, kind);
                show(" all", all);
            }
            show("around", around(a, i * 3 + j));
            struct both place = {1, a, 2};
            change(&place, (whole)words[j]);
            change(&place, -5);
            show("place", place.value);
            printf("%d %d\n", place.before, place.behind);
            show("seventh", seventh(1, 2, 3, 4, 5, a, ~a));
            show("narrow", (wide)narrow((signed char)words[i], (short)words[j], (int)words[i], (long)words[j]));
        }
    return 0;
}
