/* volatile, threads, atomics, bit fields, aliases, weak symbols, struct passing */
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static atomic_int total;
static atomic_llong wide;
static _Atomic uint8_t narrow;
static _Atomic uint16_t half;
static int plain;
static atomic_flag lock = ATOMIC_FLAG_INIT;
static __thread int own = 7;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static long guarded;

static void *work(void *p) {
    int n = *(int *)p;
    for (int i = 0; i < 20000; i++) {
        atomic_fetch_add(&total, n);
        atomic_fetch_sub_explicit(&wide, 3, memory_order_relaxed);
        atomic_fetch_add(&narrow, 1);
        atomic_fetch_xor(&half, (uint16_t)i);
        while (atomic_flag_test_and_set_explicit(&lock, memory_order_acquire)) {
        }
        plain += n;
        atomic_flag_clear_explicit(&lock, memory_order_release);
        int seen = atomic_load(&total);
        while (!atomic_compare_exchange_weak(&total, &seen, seen + 1)) {
        }
        pthread_mutex_lock(&mutex);
        guarded += own;
        pthread_mutex_unlock(&mutex);
        own++;
        if (own > 9) own = 7;
    }
    return (void *)(intptr_t)own;
}

struct bits {
    unsigned a : 3;
    signed b : 5;
    unsigned long long c : 40;
    int : 0;
    unsigned d : 17;
    _Bool e : 1;
};

static struct bits change(struct bits x, int k) {
    x.a += k;
    x.b -= k;
    x.c = x.c * 3 + k;
    x.d ^= k * 77;
    x.e = !x.e;
    return x;
}

int real_name(int x) {
    return x * 3 + 1;
}

extern int other_name(int x) __attribute__((alias("real_name")));
__attribute__((weak)) int soft(int x) {
    return x - 1;
}

extern int missing(int) __attribute__((weak));

typedef struct {
    float x, y;
}  f2;

typedef struct {
    float x, y, z;
}  f3;

typedef struct {
    double x;
    int n;
}  di;

typedef struct {
    int n;
    double x;
}  id;

typedef struct {
    char c[3];
}  c3;

typedef struct {
    long a, b, c;
}  l3;

typedef struct {
    float a;
    int b;
}  fi;

typedef union {
    double d;
    long l;
    char c[8];
}  u8;

typedef struct {
    short s;
    char c;
}  sc;

__attribute__((noinline)) static f2 pf2(f2 a, f2 b) {
    return (f2){a.x + b.y, a.y - b.x};
}

__attribute__((noinline)) static f3 pf3(f3 a, float k) {
    return (f3){a.x * k, a.y + k, a.z - k};
}

__attribute__((noinline)) static di pdi(di a, id b) {
    return (di){a.x + b.x, a.n - b.n};
}

__attribute__((noinline)) static id pid(int k, id b) {
    return (id){b.n * k, b.x / k};
}

__attribute__((noinline)) static c3 pc3(c3 a) {
    char t = a.c[0];
    a.c[0] = a.c[2];
    a.c[2] = t;
    return a;
}

__attribute__((noinline)) static l3 pl3(int a, l3 b, int c) {
    return (l3){b.c + a, b.b - c, b.a * a};
}

__attribute__((noinline)) static fi pfi(fi a, fi b) {
    return (fi){a.a * b.a, a.b % b.b};
}

__attribute__((noinline)) static u8 pu8(u8 a) {
    a.l ^= 1L << 63;
    return a;
}

__attribute__((noinline)) static sc psc(sc a, sc b) {
    return (sc){a.s + b.s, a.c - b.c};
}

__attribute__((noinline)) static double many(int a, double b, long c, float d, char e, double f,
    int g, int h,     int i, l3 j, double k, double l, double m, double n, double o, double p,
    int q, di r) {
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j.a + j.b * 2 +
        j.c * 3 + k + l * 2 +         m * 3 + n * 4 + o * 5 + p * 6 + q * 7 + r.x + r.n;
}

static double sum(const char *how, ...) {
    va_list list, again;
    va_start(list, how);
    va_copy(again, list);
    double s = 0;
    for (const char *p = how; *p; p++) switch (*p) {
    case 'i':
        s = s * 1.5 + va_arg(list, int);
        break;
    case 'l':
        s = s * 1.5 + va_arg(list, long);
        break;
    case 'd':
        s = s * 1.5 + va_arg(list, double);
        break;
    case 's':
        s = s * 1.5 + strlen(va_arg(list, char *));
        break;
    case 'S':
        {
            di x = va_arg(list, di);
            s = s * 1.5 + x.x * x.n;
            break;
        }
    case 'L':
        {
            l3 x = va_arg(list, l3);
            s = s * 1.5 + x.a + x.b - x.c;
            break;
        }
    case 'x':
        s = s * 1.5 + (double)va_arg(list, long double);
        break;
    }
    va_end(list);
    s += va_arg(again, int);
    va_end(again);
    return s;
}

static int compare(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

static volatile int port;
static int probe(volatile int *p) {
    *p = 1;
    *p = 2;
    int a = *p;
    *p;
    *p = a + 3;
    return *p + port++;
}

typedef int (*step)(int);
static int one(int x) {
    return x + 1;
}

static int two(int x) {
    return x * 2;
}

static step table[] = {one, two, real_name, 0};

int main(void) {
    pthread_t t[4];
    int n[4] = {1, 2, 3, 4};
    long ends = 0;
    for (int i = 0; i < 4; i++) pthread_create(&t[i], 0, work, &n[i]);
    for (int i = 0; i < 4; i++) {
        void *r;
        pthread_join(t[i], &r);
        ends += (long)(intptr_t)r;
    }
    printf("%d %lld %d %d %d %ld %ld %d\n", total, (long long)wide, narrow, half, plain,
        guarded, ends, own);
    struct bits b = {5, -7, 123456789012ULL, 65535, 1};
    for (int i = 0; i < 5; i++) {
        b = change(b, i);
        printf("%u %d %llu %u %d\n", b.a, b.b, (unsigned long long)b.c, b.d, b.e);
    }
    printf("%d %d %d\n", other_name(4), soft(9), missing ? 1 : 0);
    f2 p = pf2((f2){1.5f, 2.5f}, (f2){3.25f, 4});
    f3 q = pf3((f3){1, 2, 3}, 0.5f);
    di r = pdi((di){1.25, 9}, (id){4, 2.5});
    id s = pid(3, (id){5, 7.5});
    c3 c = pc3((c3){{'a', 'b', 'c'}});
    l3 l = pl3(2, (l3){10, 20, 30}, 5);
    fi f = pfi((fi){1.5f, 17}, (fi){2, 5});
    u8 u = pu8((u8){.d = 3.5});
    sc z = psc((sc){300, 5}, (sc){-40, 9});
    printf("%g %g %g %g %g %g %d %d %g %.3s %ld %ld %ld %g %d %g %d %d\n", p.x, p.y, q.x, q.y,
        q.z, r.x, r.n, s.n, s.x, c.c, l.a, l.b, l.c, f.a, f.b, u.d, z.s, z.c);
    printf("%g\n", many(1, 2, 3, 4, 5, 6, 7, 8, 9, (l3){10, 11, 12}, 13, 14, 15, 16, 17, 18, 19,
        (di){20, 21}));
    printf("%.10g\n", sum("ildsSLxiiiiidddddddSd", 1, 2L, 3.5, "four", (di){1.5, 4}, (l3){1, 2,
        3}, 2.25L, 5, 6, 7, 8, 9, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, (di){2.5, 3}, 0.5));
    int v = 0;
    printf("%d %d\n", probe(&v), port);
    int k = 5;
    for (step *w = table; *w; w++) k = (*w)(k);
    printf("%d\n", k);
    int a[50];
    unsigned seed = 9;
    for (int i = 0; i < 50; i++) {
        seed = seed * 1103515245 + 12345;
        a[i] = seed >> 20;
    }
    qsort(a, 50, sizeof *a, compare);
    for (int i = 0; i < 50; i += 7) printf("%d ", a[i]);
    puts("");
    return 0;
}
