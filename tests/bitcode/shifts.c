#include <stdint.h>
#include <stdio.h>

#define HIDDEN __attribute__((noinline)) static

/* Shifts by a register, and masks that a shift or a store makes needless. */
HIDDEN uint64_t rot(uint64_t x, unsigned n) {
    return x << (n & 63) | x >> ((64 - n) & 63);
}

HIDDEN uint32_t rot32(uint32_t x, unsigned n) {
    return x << (n & 31) | x >> ((32 - n) & 31);
}

HIDDEN uint64_t top(uint64_t x, unsigned n) {
    return x >> (64 - n);
}

HIDDEN uint32_t top32(uint32_t x, unsigned n) {
    return x >> (32 - n);
}

HIDDEN int64_t sar(int64_t x, unsigned char n) {
    return x >> (n & 127 & 63);
}

HIDDEN uint64_t two(uint64_t x, unsigned a, unsigned b) {
    return (x << (a & 63)) >> (b & 63) ^ (uint64_t)a * b;
}

HIDDEN uint64_t keep(uint64_t x, unsigned a) {
    unsigned n = a & 63;
    return (x >> n) + n;
}

HIDDEN void st(uint8_t *p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

HIDDEN void st2(uint16_t *p, uint64_t v) {
    p[0] = v & 0xffff;
    p[1] = (v >> 16) & 0xffff;
    p[2] = (v & 0xff00) >> 8;
    p[3] = v & 0x7fff;
}

HIDDEN int sw(unsigned x) {
    switch (x) {
    case 5:
        return 9;
    case 6:
        return 1;
    case 7:
        return 44;
    case 8:
        return 3;
    case 9:
        return 77;
    case 11:
        return 5;
    case 12:
        return 8;
    default:
        return -1;
    }
}

HIDDEN int sww(long x) {
    switch (x) {
    case -5:
        return 9;
    case -4:
        return 1;
    case -3:
        return 44;
    case -2:
        return 3;
    case -1:
        return 77;
    case 1:
        return 5;
    case 2:
        return 8;
    default:
        return -1;
    }
}

HIDDEN int rsub(unsigned a, unsigned b, unsigned c) {
    b = a - b;
    c = b - c;
    b = c - b;
    return b * 3 + c;
}

HIDDEN long rsubl(unsigned long a, unsigned long b, long *p) {
    b = a - b;
    *p = b;
    b = *p - b + a;
    return p[1] - b;
}

int main(void) {
    uint64_t h = 0x9e3779b97f4a7c15u;
    uint8_t b[4];
    uint16_t w[4];
    long q[2] = {3, 9};
    for (unsigned i = 0; i < 200; i++) {
        h = h * 6364136223846793005u + 1442695040888963407u;
        uint64_t s = rot(h, i) + rot32(h, i) + sar(h, i) + two(h, i, i * 7) + keep(h, i);
        s += top(h, 1 + i % 64) + top32(h, 1 + i % 32);
        st(b, h >> 9);
        st2(w, h);
        s = s * 31 + b[0] + b[1] * 3 + b[2] * 5 + b[3] * 7;
        s = s * 31 + w[0] + w[1] * 3 + w[2] * 5 + w[3] * 7;
        s += sw(i % 16) * 5 + sww((long)(i % 12) - 7) + rsub(h, i, s) + rsubl(h, i, q);
        printf("%llx\n", (unsigned long long) s);
    }
}
