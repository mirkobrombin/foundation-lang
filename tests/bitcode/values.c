/* records, variable arguments, long jumps, wide integers and floats, memory and text of C */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <setjmp.h>
#include <stdint.h>

static int fib(int n) {
    return n < 2 ? n:fib(n - 1) + fib(n - 2);
}

struct P {
    int x;
    double y;
    char s[20];
};

struct S {
    long a, b;
};

struct F {
    float a, b;
};

struct M {
    double d;
    long l;
};

struct B {
    long a[5];
};

static struct P mk(int i) {
    struct P p;
    memset(&p, 0, sizeof p);
    p.x = i;
    p.y = i * 1.5;
    snprintf(p.s, sizeof p.s, "p%d", i);
    return p;
}

static struct S sw(struct S s) {
    struct S r = {s.b, s.a};
    return r;
}

static struct F ff(struct F f) {
    struct F r = {f.b * 2, f.a * 3};
    return r;
}

static struct M mm(struct M m, int k) {
    m.d += k;
    m.l -= k;
    return m;
}

static long bb(int q, struct B b, int z) {
    return b.a[0] + b.a[4] * q + z;
}

static int sum(int n, ...) {
    va_list a, b;
    va_start(a, n);
    va_copy(b, a);
    int t = 0;
    for (int i = 0; i < n; i++) t += va_arg(a, int);
    for (int i = 0; i < n; i++) t += 2 * va_arg(b, int);
    va_end(a);
    va_end(b);
    return t;
}

static double dsum(int n, ...) {
    va_list a;
    va_start(a, n);
    double t = 0;
    for (int i = 0; i < n; i++) {
        t += va_arg(a, double);
        t += va_arg(a, int);
    }
    va_end(a);
    return t;
}

static int sel(int x) {
    switch (x) {
    case 0:
        return 5;
    case 1:
    case 2:
    case 3:
        return 9;
    case 100:
        return 7;
    case -5:
        return 1;
    case 200:
        x++;
    default:
        return x * 2;
    }
}

static jmp_buf jb;
static int depth;
static void thrower(int k) {
    if (k == 0) longjmp(jb, 7);
    depth++;
    thrower(k - 1);
}

static int catcher(int a) {
    volatile int v = a;
    int w = a * 2;
    int r = setjmp(jb);
    if (r == 0) {
        v += 1;
        thrower(4);
    }
    return v * 100 + w + r;
}

static signed char nar(signed char c, unsigned char u, short s) {
    c += u;
    s = (short)(s * 3);
    return (signed char)(c ^ s);
}

int cmpi(const void *a, const void *b) {
    return *(const int*)a-*(const int*)b;
}

int g = 5;
static int arr[] = {3, 1, 2};
const char *names[] = {"a", "bb", "ccc"};
int *gp = &arr[2];
static double tab[4] = {1.5, 2.5};
int (*fp)(int) = sel;
_Thread_local int tl = 9;
static _Thread_local int tz;
int main(int argc, char**argv) {
    printf("%d\n", fib(20));
    struct P p = mk(7);
    printf("%d %f %s\n", p.x, p.y, p.s);
    struct S s = {1, 2};
    s = sw(s);
    printf("%ld %ld\n", s.a, s.b);
    struct F f = {1.5f, 2.5f};
    f = ff(f);
    printf("%g %g\n", f.a, f.b);
    struct M m = {1.25, 10};
    m = mm(m, 3);
    printf("%g %ld\n", m.d, m.l);
    struct B b = {{1, 2, 3, 4, 5}};
    printf("%ld\n", bb(3, b, 100));
    printf("%d %g\n", sum(8, 1, 2, 3, 4, 5, 6, 7, 8), dsum(10, 1.5, 1, 2.5, 2, 3.5, 3, 4., 4,
        5., 5, 6., 6, 7., 7, 8., 8, 9., 9, 10., 10));
    for (int i = -6; i < 5; i++) printf("%d ", fp(i));
    printf("%d %d\n", sel(100), sel(200));
    printf("%d\n", catcher(5));
    for (int i = 0; i < 300; i += 37) printf("%d ", nar(i, i * 3, i * 7));
    puts("");
    int v[50];
    for (int i = 0; i < 50; i++) v[i] = (i * 7919) % 101;
    qsort(v, 50, 4, cmpi);
    for (int i = 0; i < 50; i++) printf("%d ", v[i]);
    puts("");
    printf("%d %d %s %d %g %d %d\n", g, arr[1], names[2], *gp, tab[1], ++tl, ++tz);
    uint64_t h = 1469598103934665603ull;
    for (const char *q = "hello world"; *q; q++) {
        h ^= (unsigned char) * q;
        h *= 1099511628211ull;
    }
    printf("%llx %lld %g\n", (unsigned long long)h, (long long)h / 1000, (double)h);
    double d = 0;
    for (int i = 1; i < 1000; i++) d += 1.0 / i * (i&1 ? 1:-1);
    printf("%.17g %d %u %lld\n", d, (int)(d * 1000), (unsigned)(d * 3e9), (long long)(d * 1e12));
    printf("%llu\n", (unsigned long long)(d * 2e19));
    __int128 q = (__int128)(h >> 2) * -(long long)(h >> 3);
    printf("%llx %llx\n", (unsigned long long)(q >> 64), (unsigned long long)(q % 1000007));
    long double ld = 1.0L / 3;
    ld = ld * 7 + argc;
    printf("%.20Lg %d\n", ld, (int)(ld > 3.0L));
    int k = 0;
    while (1) {
        if (k > 10) break;
        if (k % 3 == 0) {
            k += 2;
            continue;
        }
        k++;
        for (int z = 0; z < 3; z++) {
            if (z == 2 && k > 7) goto out;
        }
    }
out:
    printf("%d\n", k);
    return 0;
}
