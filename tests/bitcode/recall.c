#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define HIDDEN __attribute__((noinline)) static

/* What a block just stored is still in a register, unless something else can have written there. */
typedef struct {
    uint64_t a, b, c, d;
    uint32_t e;
    int f;
    uint8_t g;
    signed char h;
    short i;
    double x;
    float y;
    uint64_t t[4];
} S;

HIDDEN void sip(S *s) {
    for (int i = 0; i < 3; i++) {
        s->a += s->b;
        s->b = s->b << 13 | s->b >> 51;
        s->b ^= s->a;
        s->a = s->a << 32 | s->a >> 32;
        s->c += s->d;
        s->d = s->d << 16 | s->d >> 48;
        s->d ^= s->c;
        s->a += s->d;
        s->d = s->d << 21 | s->d >> 43;
        s->d ^= s->a;
    }
}

HIDDEN int over(S *s) {
    s->e = 0x11223344;
    uint8_t *p = (uint8_t *)&s->e;
    p[1] = 0xaa;
    uint32_t v = s->e;
    s->e = 5;
    *(uint16_t *)p = 7;
    return v + s->e;
}

HIDDEN int alias(S *s, uint32_t *q) {
    s->e = 1;
    *q = 2;
    int r = s->e;
    s->e = 3;
    r = r * 10 + *q;
    *q = 4;
    s->e = 5;
    return r * 10 + *q;
}

HIDDEN long narrow(S *s, long v) {
    s->g = v;
    s->h = v;
    s->i = v;
    s->f = v;
    s->e = v;
    long r = s->g;
    r = r * 3 + s->h;
    r = r * 3 + s->i;
    r = r * 3 + s->f;
    return r * 3 + s->e;
}

HIDDEN double real(S *s, double v) {
    s->x = v;
    s->y = v;
    double r = s->x + s->y;
    s->x = r;
    *(uint64_t *)&s->x ^= 1ull << 63;
    return s->x;
}

HIDDEN uint64_t idx(uint64_t *t, long i, long j) {
    t[i] = i + 7;
    t[j] = j;
    uint64_t r = t[i];
    t[i] = r + 1;
    t[i + 1] = r + 2;
    r += t[i];
    i = t[i] & 3;
    t[i] = 9;
    return r * 31 + t[i];
}

HIDDEN int vol(volatile int *p) {
    *p = 1;
    *p = 2;
    int a = *p;
    int b = *p;
    *p = a + b;
    return *p;
}

HIDDEN uint64_t self(uint64_t **p) {
    uint64_t **q = (uint64_t **)*p;
    q[1] = (uint64_t *)5;
    p = (uint64_t **)*p;
    return (uint64_t)p[1];
}

HIDDEN void call(S *s) {
    s->e = 1;
    memset(s, 0, 8);
    s->e = 2;
    s->a = 1;
    s->a = 2;
    if (s->e > 1) s->a = 3;
}

HIDDEN void acc(uint64_t *a, const uint64_t *d) {
    for (int i = 0; i < 4; i++) {
        uint64_t v = d[i];
        a[i ^ 1] += v;
        a[i] += (uint32_t)v * (v >> 32);
    }
}

HIDDEN void step(uint32_t *p, int n) {
    while (n--) {
        p[0] = n;
        p[1] = p[0] + 1;
        p[0] = p[1] ^ 3;
        p++;
        p[0] += p[-1];
    }
}

int main(void) {
    S s;
    memset(&s, 0, sizeof s);
    s.a = 1;
    s.b = 2;
    s.c = 3;
    s.d = 4;
    sip(&s);
    printf("%lx %lx %lx %lx\n", s.a, s.b, s.c, s.d);
    printf("%d\n", over(&s));
    uint32_t o;
    printf("%d\n", alias(&s, &o));
    printf("%d\n", alias(&s, &s.e));
    for (long v = -300; v < 70000; v += 997) printf("%ld ", narrow(&s, v * 123457));
    printf("\n%f\n", real(&s, 1.1));
    uint64_t t[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) printf("%lu ", idx(t, i, j));
    int z = 0;
    printf("\n%d\n", vol(&z));
    uint64_t b[2] = {0, 3};
    uint64_t *bb = b;
    uint64_t **pp = &bb;
    printf("%lu\n", self(pp));
    call(&s);
    printf("%lu %u\n", s.a, s.e);
    uint64_t d[4] = {0x123456789abcdefull, 99, 0xffffffffffffffffull, 1ull << 40};
    acc(t, d);
    acc(t, d);
    for (int i = 0; i < 8; i++) printf("%lu ", t[i]);
    uint32_t w[20] = {3};
    step(w, 18);
    for (int i = 0; i < 20; i++) printf("%u ", w[i]);
    puts("");
    return 0;
}
