#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Pointers that move on before every access, with ways out between the steps.

static unsigned char left[600], right[600];

__attribute__((noinline)) static long matches(const unsigned char *a, const unsigned char *b,
                                              const unsigned char *end) {
    const unsigned char *start = a;
    do {
    } while (*++a == *++b && *++a == *++b && *++a == *++b && *++a == *++b && a < end);
    return a - start;
}

// Both pointers count after the loop.
__attribute__((noinline)) static long both(const unsigned char *a, const unsigned char *b, int n) {
    const unsigned char *first = a, *second = b;
    while (n >= 3) {
        if (*a++ != *b++) break;
        if (*a++ != *b++) break;
        b += 2;
        if (*a++ != *b) break;
        b -= 1;
        n -= 3;
    }
    return (a - first) * 1000 + (b - second);
}

__attribute__((noinline)) static uint32_t backwards(const uint16_t *p, unsigned n) {
    uint32_t sum = 7;
    p += n;
    do {
        sum = sum * 31 + *--p;
        if (sum == 5) return 1;
        sum ^= *--p;
        sum += p[1] + p[-1 + 1];
        n -= 2;
    } while (n != 0);
    return sum;
}

struct pair {
    int32_t key;
    int64_t value;
};

// A step between a read and a write through the same pointer, and one that is read itself.
__attribute__((noinline)) static int64_t records(struct pair *p, int count, struct pair **last) {
    int64_t sum = 0;
    while (count-- > 0) {
        p->value += p->key;
        p++;
        p->key ^= (int32_t)p[-1].value;
        p++;
        sum += p[-1].value - p[-2].key;
        if (sum == 12345) break;
        *last = p;
        p++;
        p[-1].value = sum;
    }
    return sum;
}

// The pointer comes back changed by something else than a step.
__attribute__((noinline)) static unsigned hops(const unsigned char *p, unsigned n) {
    unsigned sum = 0;
    while (n--) {
        p++;
        sum += *p;
        p++;
        p += *p & 3;
        sum = sum * 3 + *p;
        p++;
        if (sum & 0x80000000u) p = left + (sum & 255);
        sum ^= *p;
    }
    return sum;
}

// Masks that only a branch reads, of both widths.
__attribute__((noinline)) static int masks(uint64_t x, uint32_t y, uint64_t z) {
    int out = 0;
    if (x & 7) out |= 1;
    if (x & 0x80) out |= 2;
    if (x & 0x80000000u) out |= 4;
    if (x & 0xffffffff00000000u) out |= 8;
    if (x & 0x8000000000000000u) out |= 16;
    if (y & 0x80000000u) out |= 32;
    if (y & 0xff00) out |= 64;
    if (x & z) out |= 128;
    if ((uint32_t)x & y) out |= 256;
    if ((uint32_t)(x & z) == 0) out |= 512;
    if (!(x & 0xffffffffffffff80u)) out |= 1024;
    return out;
}

// Counters that a test follows, before and after a copy.
__attribute__((noinline)) static int counters(int n, unsigned long m) {
    int steps = 0;
    while (--n != 0) {
        int old = n;
        steps += old & 1;
        if (n < -5) break;
        if ((m = m - 3) == 0) return steps + 1000;
        if ((long)m < 0) return steps + 2000 + n;
        steps++;
    }
    return steps * 2 + (int)m;
}

__attribute__((noinline)) static long order(long a, long b, long c, long d, long e, long f) {
    long low = b - a, high = a - b, sum = 0;
    for (long i = 0; i < 5; i++) {
        long x = c * i + low, y = d ^ i, z = high + e;
        sum += x * y - z;
        low += f;
        high -= sum & 15;
    }
    return sum + a * 3 - b * 5 + c * 7 - d * 11 + e * 13 - f * 17;
}

int main(void) {
    for (int i = 0; i < 600; i++) left[i] = right[i] = (unsigned char)(i * 7 + i / 11);
    for (int at = 1; at < 40; at++) {
        right[at] ^= 1;
        printf("%ld ", matches(left, right, left + 64));
        printf("%ld ", both(left, right, 60));
        right[at] ^= 1;
    }
    printf("\n%ld %ld\n", matches(left, right, left + 256), both(left, right, 300));
    uint16_t words[64];
    for (int i = 0; i < 64; i++) words[i] = (uint16_t)(i * 2654435761u >> 9);
    printf("%u %u %u\n", backwards(words, 2), backwards(words, 10), backwards(words, 64));
    struct pair pairs[40];
    memset(pairs, 0, sizeof pairs);
    for (int i = 0; i < 40; i++) {
        pairs[i].key = i * 3 - 20;
        pairs[i].value = i * 1000 - 7;
    }
    struct pair *last = pairs;
    long long sum = records(pairs, 12, &last);
    printf("%lld %ld", sum, (long)(last - pairs));
    for (int i = 0; i < 40; i++) printf(" %d:%lld", pairs[i].key, (long long)pairs[i].value);
    printf("\n%u %u\n", hops(left, 9), hops(left + 17, 60));
    uint64_t seeds[] = {0, 1, 7, 8, 0x80, 0x7f, 0x80000000u, 0x100000000u, 0x8000000000000000u,
                        0xffffffffffffffffu, 0xffffff80u, 0x7fffffffffffffffu, 0xff00};
    int count = (int)(sizeof seeds / sizeof *seeds);
    for (int i = 0; i < count; i++)
        for (int k = 0; k < count; k++)
            printf("%d ", masks(seeds[i], (uint32_t)seeds[k], seeds[(i + k) % count]));
    printf("\n%d %d %d %d %d\n", counters(10, 100), counters(10, 9), counters(10, 10),
           counters(1, 5), counters(0, 1000));
    printf("%ld %ld\n", order(1, 2, 3, 4, 5, 6), order(-9, 80, 7, -60, 5, 4));
    return 0;
}
