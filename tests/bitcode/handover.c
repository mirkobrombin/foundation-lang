#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define HIDDEN __attribute__((noinline)) static

/* The last call of a function can return in place of it. */
typedef struct {
    long a, b, c;
} big;

typedef struct {
    long a, b;
} two;

typedef struct {
    double a;
    long b;
} mix;

HIDDEN long double ld(int x) {
    return x * 1.5L;
}

HIDDEN void dropld(int x) {
    ld(x);
}

HIDDEN big mk(long x) {
    big b = {x, x + 1, x + 2};
    return b;
}

HIDDEN big mk2(long x) {
    return mk(x + 1);
}

HIDDEN void dropbig(long x) {
    mk(x);
}

HIDDEN two tw(long x) {
    two t = {x, ~x};
    return t;
}

HIDDEN two tw2(long x) {
    return tw(x * 3);
}

HIDDEN mix mx(long x) {
    mix t = {x / 3.0, ~x};
    return t;
}

HIDDEN mix mx2(long x) {
    return mx(x * 3);
}

HIDDEN long sum(big b, long x) {
    return b.a + b.b * x + b.c;
}

HIDDEN long pass(big b, long x) {
    return sum(b, x + 1);
}

HIDDEN long many(long a, long b, long c, long d, long e, long f, long g, long h) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e+6 * f + 7 * g + 8 * h;
}

HIDDEN long many2(long a, long b, long c, long d, long e, long f, long g, long h) {
    return many(h, g, f, e, d, c, b, a);
}

HIDDEN long look(const long *p) {
    return p[0] + p[1];
}

HIDDEN long lend(long x) {
    long v[2] = {x, x * 7};
    return look(v);
}

HIDDEN int va(const char *f, ...) {
    va_list l;
    va_start(l, f);
    int r = 0;
    while (*f) {
        r = r * 31 + (*f++ == 'd' ? va_arg(l, int) : (int)(va_arg(l, double) * 8));
    }
    va_end(l);
    return r;
}

HIDDEN int vb(double d, int i) {
    return va("dfd", i, d, i + 1);
}

HIDDEN int vaf(char *b, const char *f, va_list l) {
    return vsprintf(b, f, l);
}

HIDDEN int vp(char *b, const char *f, ...) {
    va_list l;
    va_start(l, f);
    int r = vaf(b, f, l);
    va_end(l);
    return r;
}

HIDDEN signed char nar(int x) {
    return (signed char)x;
}

HIDDEN int nar2(int x) {
    return nar(x * 77);
}

HIDDEN unsigned char nar3(int x) {
    return nar(x * 77);
}

HIDDEN double fl(double x) {
    return x * x;
}

HIDDEN double fl2(int x) {
    return fl(x + .5);
}

HIDDEN float fl3(int x) {
    return fl(x + .25);
}

typedef long (*op)(long, long);
HIDDEN long add(long a, long b) {
    return a + b;
}

HIDDEN long sub(long a, long b) {
    return a - b;
}

op ops[2] = {add, sub};
HIDDEN long go(int k, long a, long b) {
    return ops[k & 1](b, a);
}

HIDDEN long deep(long n, long a) {
    return n == 0 ? a : (n & 1 ? deep(n - 1, a + n) : go(n, a, n) & 1 ? deep(n - 1, a * 3) : deep(n - 1, a - 1));
}

HIDDEN long keep(long a, long b, long c) {
    long s = add(a, b);
    s += sub(b, c);
    s ^= add(c, s);
    return go((int) s, s * a, b + c);
}

HIDDEN long fill(const long *p, long n) {
    long seen[32];
    for (long i = 0; i < 32; i++) seen[i] = n - i;
    long s = 0;
    for (long i = 0; i < n; i++) s += p[i] ^ seen[i & 31];
    return s + look(seen);
}

/* The callee reads storage that the caller took from the stack, so the caller stays. */
HIDDEN long room(long n) {
    long v[n];
    for (long i = 0; i < n; i++) v[i] = i * n;
    return fill(v, n);
}

int main(void) {
    char b[64];
    for (int i = 0; i < 40; i++) dropld(i);
    printf("%.3Lf\n", ld(7) + ld(9));
    dropbig(4);
    big g = mk2(5);
    two t = tw2(9);
    mix m = mx2(10);
    printf("%ld %ld %ld %ld %ld %.3f %ld\n", g.a, g.b, g.c, t.a, t.b, m.a, m.b);
    printf("%ld %ld %ld\n", pass(g, 4), many2(1, 2, 3, 4, 5, 6, 7, 8), lend(11));
    printf("%d %d %s\n", vb(2.5, 9), vp(b, "%d-%.2f-%s", 5, 1.25, "x"), b);
    printf("%d %d %.2f %.2f\n", nar2(5), nar3(5), fl2(3), fl3(3));
    printf("%ld %ld %ld %ld\n", go(0, 3, 4), go(1, 3, 4), deep(20000, 1), keep(3, 5, 9));
    printf("%ld %ld\n", room(9), room(40));
}
