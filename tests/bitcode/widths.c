/* numbers that get wider, indexes with signs, moving pointers and early returns of C */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int row[64];
static unsigned char left[40], right[40];

static int back(int *a, int i) {
    return a[i - 1] + a[i + 2] * 2;
}

static long far(unsigned i, int k) {
    long sum = 0;
    unsigned last = i + 3;
    for (; i < last; i++) sum += row[i] + k;
    for (k = k - 2; k < 3; k++) sum = sum * 3 + row[k + 8];
    return sum + (long)k * 7 + (long)i;
}

/* The caller fills the upper halves of the registers, which mean nothing for 32 bits. */
static long dirty(void) {
    long (*volatile whole)(long, long) = (long (*)(long, long))far;
    int (*volatile near)(int *, long) = (int (*)(int *, long))back;
    long high = 0x7654321000000000;
    return whole(high | 5, high | 0xfffffffd) + near(row + 20, high | 0xfffffff8);
}

static long steps(int n) {
    int i = 0, j = n;
    long sum = 0;
    while (i < j) {
        row[i++] = i * j;
        sum += row[--j] - row[i];
        sum ^= (long)(5 - i) * (i - j);
        int old = i++;
        sum += (long)old * -3 + (i -= 1);
    }
    return sum;
}

static int limits(int a, int b) {
    unsigned wrap = (unsigned)a + 1u;
    int low = (int)wrap;
    long wide = low;
    long less = (long)(b - 1) + (long)(b * 2) + (long)(-1 - b);
    return (int)(wide >> 7) ^ (int)less ^ (int)((long)(int)(wrap * 3u) >> 33);
}

static int compare(const unsigned char *a, const signed char *b, const unsigned short *c, const short *d) {
    int bits = 0;
    bits |= (a[0] < a[1]) | (a[1] > a[2]) << 1 | (a[2] <= a[0]) << 2 | (a[3] >= a[1]) << 3;
    bits |= (b[0] < b[1]) << 4 | (b[1] > b[2]) << 5 | (a[0] == b[0]) << 6 | (a[1] != b[1]) << 7;
    bits |= (c[0] < c[1]) << 8 | (d[0] < d[1]) << 9 | (c[1] >= d[1]) << 10 | (a[0] < b[1]) << 11;
    bits |= (c[0] == a[0]) << 12 | (d[1] < a[1]) << 13;
    return bits;
}

static int same(const unsigned char *a, const unsigned char *b, const unsigned char *end) {
    const unsigned char *s = a, *start = a;
    do {
    } while (*++s == *++b && *++s == *++b && *++s == *++b && s < end);
    const unsigned char *t = s;
    s += 3;
    return (int)(s - start) * 100 + (int)(t - a) + *t++ + *t;
}

static unsigned masks(unsigned a, long b, unsigned char c) {
    unsigned x = (unsigned char)a, y = (unsigned short)(a * 3), z = c;
    unsigned long low = (unsigned)b, more = (unsigned)(b >> 3) & 0xffffffffu;
    z = (z + 200) & 0xff;
    return x + y * 5 + z + (unsigned)(low >> 5) + (unsigned)(more % 1000) + (unsigned)((b & 0xff) == x);
}

static int pick(int n) {
    if (n < 0) return n == -1;
    if (n == 0) return back(row, 1);
    if (n < 4) return row[n] * 2;
    switch (n & 3) {
    case 0: return n > 10;
    case 1: return -n;
    case 2: return (unsigned char)n;
    }
    return n * 3 + 1;
}

int main(void) {
    static const signed char sb[] = {-1, 5, -128};
    static const unsigned short uw[] = {200, 65535};
    static const short sw[] = {-3, -1};
    unsigned char ub[] = {200, 255, 3, 255};
    int i;
    for (i = 0; i < 64; i++) row[i] = i * i - 90;
    for (i = 0; i < 40; i++) left[i] = right[i] = (unsigned char)(i * 7);
    printf("%d %ld %ld\n", back(row + 9, -4), far(2, -5), dirty());
    printf("%ld %ld\n", steps(17), steps(2));
    printf("%d %d %d\n", limits(INT_MAX, 9), limits(-1, -70000), limits(41, 0));
    printf("%x\n", compare(ub, sb, uw, sw));
    ub[1] = 5;
    printf("%x\n", compare(ub, sb, uw, sw));
    right[14] = 1;
    printf("%d", same(left, right, left + 30));
    right[14] = left[14];
    printf(" %d\n", same(left, right, left + 30));
    printf("%u %u\n", masks(0x12345678, 0x7fedcba987654321, 77), masks(33, -223, 200));
    for (i = -2; i < 14; i++) printf("%d ", pick(i));
    putchar('\n');
    return 0;
}
