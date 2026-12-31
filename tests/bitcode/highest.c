#include <stdint.h>
#include <stdio.h>

#define HIDDEN __attribute__((noinline)) static

/* The place of the highest and of the lowest bit, and loops that start with a short test. */
typedef uint32_t u;
typedef uint64_t U;
HIDDEN int hi(u v) {
    return 31 - __builtin_clz(v);
}

HIDDEN int hx(u v) {
    return 31 ^ __builtin_clz(v);
}

HIDDEN int lz(u v) {
    return __builtin_clz(v);
}

HIDDEN int hl(U v) {
    return 63 - __builtin_clzll(v);
}

HIDDEN int hy(U v) {
    return 63 ^ __builtin_clzll(v);
}

HIDDEN int l2(U v) {
    return __builtin_clzll(v);
}

HIDDEN int tz(u v) {
    return __builtin_ctz(v);
}

HIDDEN int t2(U v) {
    return __builtin_ctzll(v);
}

HIDDEN int g(u v) {
    return v ? __builtin_ctz(v) : 32;
}

HIDDEN int gl(U v) {
    return v ? __builtin_clzll(v) : 64;
}

HIDDEN int ab(u v) {
    return 32 - __builtin_clz(v);
}

HIDDEN int mix(u v, u w) {
    int a = __builtin_clz(v), b = __builtin_clz(w);
    return (31 - a) * 100 + (31 ^ b) + a;
}

HIDDEN int three(u v) {
    int c = __builtin_clz(v);
    return 31 - (31 - c);
}

HIDDEN int zero(u v) {
    int r = 0;
    if (v > 0) r += 1;
    if (v < 1) r += 2;
    if (v >= 1) r += 4;
    if (v <= 0) r += 8;
    return r;
}

HIDDEN int z64(U v) {
    int r = 0;
    if (v > 0) r += 1;
    if (v < 1) r += 2;
    if (v >= 1) r += 4;
    if (v <= 0) r += 8;
    return r;
}

HIDDEN int z8(uint8_t v, uint16_t w) {
    return (v > 0) + 2 * (v < 1) + 4 * (w >= 1) + 8 * (w <= 0);
}

HIDDEN int same(int c, int x) {
    if (c > 3) {
    } else {
    }
    for (int i = 0; i < 3; i++) {
        if (x == i) continue;
    }
    return c + x;
}

HIDDEN int bits(U m, int h) {
    unsigned s = 0;
    for (; m > 0; m &= m - 1) {
        int p = (h + (int)__builtin_ctzll(m)) & 15;
        if (!p) continue;
        s = s * 31 + p;
    }
    return s;
}

HIDDEN long loop(const unsigned char *p, const unsigned char *e) {
    long n = 0;
    while (e-p >= 1) {
        switch (p[0] & 7) {
        case 0:
            p += 2;
            n += 1;
            break;
        case 1:
            p += 3;
            n += 5;
            break;
        case 2:
            p++;
            n ^= 9;
            break;
        case 3:
            p += 4;
            continue;
        case 4:
            p++;
            n *= 3;
            break;
        case 5:
            p += 2;
            if (n > 1000000) return n;
            break;
        default:
            p++;
        }
    }
    return n;
}

int main(void) {
    U x = 88172645463325252ull;
    unsigned long s = 0;
    unsigned char b[256];
    for (int i = 0; i < 4000; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        U v = x >> (i & 63);
        if (!v) v = 1;
        u w = (u)(x >> (i & 31));
        if (!w) w = 1;
        u q = (u)x >> ((i * 7) & 31);
        if (!q) q = 3;
        s = s * 131 + hi(w) + hx(w) * 2 + lz(w) * 3 + hl(v) * 5 + hy(v) * 7 + l2(v) * 11 +
            tz(w) * 13 + t2(v) * 17 + g(w) + g(0) * 19 + gl(v) + gl(0) + ab(q) * 23 + mix(w, q) +
            three(q) * 29 + zero(w) + zero(i & 1) * 3 + zero(i % 3) + z64(v) +
            z64((U)(i & 1) << 40) * 5 + z8(i, i << 8) + same(i, i & 3) + bits(x, i);
        b[i & 255] = x >> 9;
        if ((i & 255) == 255) s += loop(b, b + 200 + (i >> 8));
        if (i < 40 || i % 500 == 0) printf("%d %lu\n", i, s);
    }
    printf("%lu\n", s);
    return 0;
}
