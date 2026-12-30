#include <stdint.h>
#include <stdio.h>

// Numbers that change where they are in memory, and numbers that come from there for one use.

#define EACH(X, T) X(T, add, +) X(T, sub, -) X(T, and, &) X(T, or, |) X(T, xor, ^)
#define UPDATE(T, NAME, OP)                                                                       \
    __attribute__((noinline)) static void NAME##_##T(T *p, long i, T by) {                        \
        p[i] = (T)(p[i] OP by);                                                                   \
        p[1] = (T)(p[1] OP 3);                                                                    \
        p[i + 2] = (T)(p[i + 2] OP(T) 0xfffffffffffffff0u);                                       \
        p[2] = (T)(by OP p[2]);                                                                   \
        p[0] = (T)(p[0] OP 0x4321);                                                               \
    }                                                                                             \
    __attribute__((noinline)) static T NAME##_read_##T(const T *p, long i, T by) {                \
        T a = (T)(by OP p[i]);                                                                    \
        T b = (T)(p[i + 1] OP by);                                                                \
        return (T)(a * 3 + (b OP p[0]));                                                          \
    }

EACH(UPDATE, uint8_t)
EACH(UPDATE, int16_t)
EACH(UPDATE, uint32_t)
EACH(UPDATE, int64_t)

// The place changes between the read and the write, or another name leads to it.
__attribute__((noinline)) static void crossed(int *a, int *b, int by) {
    int old = *a;
    *b = by;
    *a = old + by;
    old = a[1];
    a[1] = 7;
    a[2] = old - a[1];
    a[1] = old ^ by;
}

// The address goes away with the result.
__attribute__((noinline)) static long follow(long *p, long mask) {
    p = (long *)(mask & *p);
    p = (long *)((long)p + p[1]);
    return (long)p - *p;
}

struct wide {
    long a;
    int b;
    unsigned c;
    short d;
    unsigned char e;
};

// More numbers at once than there are registers.
__attribute__((noinline)) static long crowded(struct wide *w, const long *p, long i, long n) {
    long a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5], g = p[6], h = p[7];
    long x = 1, y = 2, z = 3, t = 4, u = 5, v = 6;
    for (long k = 0; k < n; k++) {
        a += p[i];
        b ^= p[k & 7];
        c -= p[(a & 3) + 1];
        d |= p[b & 7] & e;
        e += w->a;
        w->a -= f;
        f ^= w->c;
        w->b = (int)((unsigned)w->b + (unsigned)g);
        g += w->b;
        w->c ^= (unsigned)h;
        h -= a;
        w->d = (short)(w->d + k);
        w->e = (unsigned char)(w->e | (x & 0x11));
        x += y & p[k & 3];
        y ^= z;
        z += t - p[2];
        t ^= u;
        u += v;
        v = (int)((unsigned)v + (unsigned)p[k & 7]);
        i = (i + 1) & 7;
    }
    return a + b * 3 + c * 5 + d * 7 + e * 11 + f * 13 + g * 17 + h * 19 + x + y + z + t + u + v;
}

// Every register is taken, also the one that counts shifts, while numbers come from memory.
struct knot {
    long value;
    unsigned short mark;
    unsigned char bits;
    struct knot *next;
};

struct knot ring[4] = {
    {5, 70, 8, ring + 1}, {-9, 11, 12, ring + 2}, {13, 15, 16, ring + 3}, {-17, 19, 200, ring}};
unsigned char bytes[8] = {3, 141, 215, 144, 12, 64, 190, 224};
unsigned words[8] = {154, 82, 248, 126, 125, 187, 64, 159};
unsigned long total = 0xcbf29ce484222325u;

__attribute__((noinline)) static unsigned long full(unsigned a, unsigned char b, unsigned char c) {
    int v = b | 3;
    int w = c & bytes[(c + v) & 7];
    long x = (unsigned long)v < words[v & 7] ? 0x100000001b3 : 1;
    for (unsigned k = 0; k < 2; k++) {
        ring[v & 3].mark ^= ring[k & 3].bits;
        total = (total ^ (unsigned long)ring[c & 3].next->value) * 0x100000001b3u;
    }
    unsigned short y = (unsigned short)(c & words[b & 7]);
    a = (unsigned)(65535ul << (y & 63));
    return b + a * 3ul + w * 5ul + x * 7ul + c * 9ul + v * 11ul + y * 13ul + words[b & 7];
}

static volatile int seen = 5;

int main(void) {
#define SHOW(T, NAME, OP)                                                                         \
    {                                                                                             \
        T p[6] = {(T)0x1122334455667788, (T)-5, 77, (T)0x8000, (T)0xfedcba9876543210, 9};         \
        NAME##_##T(p, 1, (T)0x9f);                                                                \
        NAME##_##T(p, 3, (T)-2);                                                                  \
        for (int i = 0; i < 6; i++) printf("%llx ", (unsigned long long)p[i]);                    \
        printf(#NAME " %llx\n", (unsigned long long)NAME##_read_##T(p, 2, (T)0x1234567));         \
    }
    EACH(SHOW, uint8_t)
    EACH(SHOW, int16_t)
    EACH(SHOW, uint32_t)
    EACH(SHOW, int64_t)
    int a[4] = {1, 2, 3, 4};
    crossed(a, a, 10);
    crossed(a + 1, a, 3);
    printf("%d %d %d %d\n", a[0], a[1], a[2], a[3]);
    long chain[4] = {0, 0, 40, 0};
    chain[0] = (long)&chain[1];
    chain[2] = 8;
    printf("%ld\n", follow(chain, -1) - (long)&chain[2]);
    struct wide w = {100, -200, 300, -400, 5};
    long p[8] = {3, -7, 1000003, 0xffffffffff, -9, 64, 0x7fffffff, 12};
    printf("%ld ", crowded(&w, p, 3, 50));
    printf("%ld %d %u %d %d\n", w.a, w.b, w.c, w.d, w.e);
    unsigned long sum = 1;
    for (int i = 0; i < 6; i++) {
        sum += full((unsigned)sum, (unsigned char)(sum * 5 + 6), (unsigned char)(sum >> 7));
        printf("%lx %lx\n", sum, total);
    }
    seen += 3;
    seen ^= seen & 6;
    printf("%d\n", seen);
    return 0;
}
