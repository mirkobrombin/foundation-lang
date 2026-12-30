/* switches of many shapes, narrow arithmetic, conversions, compares, variable arrays,
    computed calls */
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define NOINLINE __attribute__((noinline)) static

NOINLINE int dense(int x) {
    switch (x) {
    case 0:
        return 5;
    case 1:
        return 9;
    case 2:
        return 1;
    case 3:
        return 77;
    case 4:
        return 3;
    case 5:
        return 8;
    case 6:
        return 2;
    case 7:
        return 11;
    default:
        return -1;
    }
}

NOINLINE int holes(int x) {
    switch (x) {
    case 10:
        return 1;
    case 12:
        return 2;
    case 13:
    case 14:
        return 3;
    case 17:
        return 4;
    case 19:
        return 5;
    case 20 ... 23:
        return 6;
    case 25:
        return 7;
    case 28:
        return 8;
    }
    return x;
}

NOINLINE int below(int x) {
    switch (x) {
    case -5:
        return 1;
    case -4:
        return 2;
    case -3:
        return 3;
    case -2:
        return 4;
    case -1:
        return 5;
    case 0:
        return 6;
    case 1:
        return 7;
    case 2:
        return 8;
    default:
        return 0;
    }
}

NOINLINE int sparse(long x) {
    switch (x) {
    case LONG_MIN:
        return 1;
    case -1:
        return 2;
    case 0:
        return 3;
    case 1000:
        return 4;
    case 1L << 40:
        return 5;
    case LONG_MAX:
        return 6;
    default:
        return 7;
    }
}

NOINLINE int small(signed char c) {
    switch (c) {
    case -128:
        return 1;
    case -127:
        return 2;
    case -1:
        return 3;
    case 0:
        return 4;
    case 1:
        return 5;
    case 126:
        return 6;
    case 127:
        return 7;
    }
    return 0;
}

NOINLINE int all(unsigned char c) {
    switch (c >> 5) {
    case 0:
        return 3;
    case 1:
        return 1;
    case 2:
        return 4;
    case 3:
        return 15;
    case 4:
        return 9;
    case 5:
        return 2;
    case 6:
        return 6;
    case 7:
        return 5;
    }
    return 99;
}

NOINLINE const char *text(int x) {
    switch (x) {
    case 100:
        return "a";
    case 101:
        return "b";
    case 102:
        return "c";
    case 103:
        return "d";
    case 104:
        return "e";
    case 105:
        return "f";
    case 106:
        return "g";
    }
    return "none";
}

NOINLINE int machine(const unsigned char *p) {
    int s = 0, n = 0, back = 3;
    for (;;) switch (*p++) {
    case 0:
        return s;
    case 1:
        s += 1;
        break;
    case 2:
        s *= 2;
        break;
    case 3:
        s -= 7;
        break;
    case 4:
        n = s;
        break;
    case 5:
        s ^= n;
        break;
    case 6:
        if (back-- > 0) p -= 5;
        break;
    case 7:
        s = s << 1 | n & 1;
        break;
    case 8:
        s = ~s;
        break;
    case 9:
        s += *p++;
        break;
    default:
        s += 1000;
    }
}

NOINLINE void widths(int64_t v) {
    int8_t a = v;
    uint8_t b = v;
    int16_t c = v;
    uint16_t d = v;
    int32_t e = v;
    uint32_t f = v;
    printf("%d %d %d %d %d %u %d %d %d %d\n", a, b, c, d, e, f, (int8_t)(a + 1),
        (uint8_t)(b * 3), (int16_t)(c << 2), (uint16_t)(d - 9));
    printf("%d %d %d %d %d\n", a < b, c < (int)d, (unsigned)e < f, a / 3, c % 7);
    printf("%lld %llu %d %d\n", (long long)(e >> 3), (unsigned long long)(f >> 3),
        (int8_t)(a >> 2), (uint8_t)(b >> 2));
}

NOINLINE void reals(double x) {
    float f = (float)x;
    printf("%.17g %.9g %d %d %d %d\n", x, f, x < 1, x > 1, x == x, !(x >= 1));
    if (fabs(x) < 1e9) printf("%d %ld %u %d %d\n", (int)x, (long)x, (unsigned)(int64_t)x,
        (short)(int)x, (char)(int)x);
    printf("%.17g %.17g %.17g %d\n", sqrt(fabs(x)), floor(x), x * f - 3, signbit(x) != 0);
}

NOINLINE unsigned long long unsignedReal(double x) {
    return (unsigned long long)x;
}

NOINLINE double realUnsigned(unsigned long long x) {
    return (double)x;
}

NOINLINE float floatUnsigned(unsigned long long x) {
    return (float)x;
}

NOINLINE int local(int n) {
    int a[n + 1];
    int s = 0;
    for (int i = 0; i <= n; i++) a[i] = i * i;
    for (int i = n; i >= 0; i -= 3) {
        char b[i + 1];
        memset(b, i, i + 1);
        s += a[i] + b[i / 2];
    }
    return s;
}

NOINLINE int jumps(int x) {
    static void *to[] = {&&a, &&b, &&c, &&d};
    int s = 0;
    goto *to[x & 3];
a:
    s += 1;
b:
    s += 10;
    if (s > 60) goto d;
c:
    s += 100;
    x += 3;
    if (s < 300) goto *to[x & 3];
d:
    return s;
}

int main(void) {
    for (int i = -8; i < 32; i++) printf("%d %d %d %d %s %d;", dense(i), holes(i), below(i),
        all(i * 37), text(i + 80), small(i * 16));
    puts("");
    long s[] = {LONG_MIN, LONG_MIN + 1, -1, 0, 1, 999, 1000, 1L << 40, (1L << 40) + 1, LONG_MAX};
    for (int i = 0; i < 10; i++) printf("%d ", sparse(s[i]));
    puts("");
    for (int i = -128; i < 128; i++) printf("%d", small(i));
    puts("");
    printf("%d %d %d %d\n", dense(INT_MAX), dense(INT_MIN), below(INT_MIN), holes(INT_MAX));
    printf("%d\n", machine((const unsigned char[]){1, 2, 9, 200, 4, 7, 5, 6, 8, 3, 77, 1, 0}));
    int64_t v[] = {0, 1, -1, 127, 128, 255, 256, -128, -129, 32767, 32768, 65535, 65536,
        INT_MAX, INT_MIN, 0x123456789abcdef0, INT64_MIN};
    for (int i = 0; i < 17; i++) widths(v[i]);
    double r[] = {0, -0.0, 1, -1.5, 3.999999, 1e8, -123456.789, 1e300, INFINITY, NAN, 1e-310};
    for (int i = 0; i < 11; i++) reals(r[i]);
    printf("%llu %llu %llu\n", unsignedReal(1.8e19), unsignedReal(5.5),
        unsignedReal(9223372036854775808.0));
    printf("%.17g %.17g %.9g %.9g\n", realUnsigned(~0ULL), realUnsigned((1ULL << 63) + 1025),
        floatUnsigned(~0ULL >> 1), floatUnsigned((1ULL << 63) + (1ULL << 39) + 1));
    printf("%d %d %d\n", local(10), local(0), local(100));
    for (int i = 0; i < 4; i++) printf("%d ", jumps(i));
    puts("");
    return 0;
}
