/* One comparison answers two questions in blocks that follow each other. */
#include <limits.h>
#include <stdio.h>

#define KEEP __attribute__((noinline))

static KEEP int order(int a, int b) {
    if (a == b) return 0;
    return a > b ? 1 : -1;
}
static KEEP int orderWithout(unsigned a, unsigned b) {
    if (a == b) return 0;
    if (a < b) return -1;
    return 1;
}
static KEEP int orderLong(long a, long b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}
/* The difference of two bytes never overflows. */
static KEEP int bytes(const unsigned char *a, const unsigned char *b) {
    int d = (int)*a - (int)*b;
    if (d == 0) return 10;
    if (d > 0) return 11;
    return 12;
}
/* This one wraps around, so its sign says nothing about the order. */
static KEEP int wraps(unsigned a, unsigned b) {
    int d = (int)(a - b);
    if (d == 0) return 20;
    if (d > 0) return 21;
    return 22;
}
static KEEP int above(unsigned a, unsigned b) {
    unsigned d = a - b;
    if (d == 0) return 30;
    if (d > 5) return 31;
    return 32;
}
static KEEP int count(int n) {
    int total = 0;
    do { total += n; n--; if (n == 7) total ^= 1; } while (n > 0);
    return total;
}
static KEEP int mask(long a, long b) {
    long m = a & b;
    if (m == 0) return 40;
    if (m < 0) return 41;
    return 42;
}
static KEEP int text(const unsigned char *a, const unsigned char *b) {
    unsigned char x = a[0], y = b[0];
    if (x != y) return x > y;
    x = a[1]; y = b[1];
    if (x != y) return x > y;
    x = a[2]; y = b[2];
    if (x != y) return x > y;
    return 2;
}
static KEEP int limits(const unsigned char *a) {
    if (*a == 200) return 1;
    if (*a > 200) return 2;
    return 3;
}
static KEEP int signedLimits(const signed char *a) {
    if (*a == -3) return 1;
    if (*a > -3) return 2;
    return 3;
}
static KEEP int lowest(int a) {
    if (a == INT_MIN) return 1;
    if (a < INT_MIN + 1) return 2;
    if (a <= INT_MIN) return 4;
    return 3;
}
/* The numbers live on past the calls, so the frame opens behind the first answer. */
static KEEP long late(long a, long b, long c) {
    if (a == b) return c;
    if (a < b) return order((int)a, (int)c) + b * 3 + orderLong(b, c) + a;
    return orderLong(a, c) * 5 + b + order((int)c, (int)b) + a;
}
static KEEP double choose(int a, int b, double x, double y) {
    if (a == b) return x;
    return a > b ? y : x + y;
}

int main(void) {
    static const int n[] = {INT_MIN, INT_MIN + 1, -70000, -6, -1, 0, 1, 5, 6, 200, 70000, INT_MAX - 1, INT_MAX};
    static const unsigned char t[][3] = {{0, 0, 0}, {0, 200, 1}, {127, 128, 255}, {128, 127, 1}, {200, 0, 9},
        {200, 0, 8}, {201, 255, 255}, {253, 1, 1}, {255, 255, 255}};
    unsigned long sum = 0;
    int many = sizeof n / sizeof *n, rows = sizeof t / sizeof *t;
    for (int i = 0; i < many; i++) {
        printf("%d:", n[i]);
        for (int k = 0; k < many; k++) {
            int a = n[i], b = n[k];
            printf(" %d%d%d%d%d%d", order(a, b), orderWithout(a, b), orderLong(a, b), wraps(a, b), above(a, b), mask(a, b));
            printf(" %ld", late(a, b, a ^ b));
            printf(" %d", mask(a * (1l << 31), b * (1l << 31)));
            sum = sum * 31 + (unsigned long)(choose(a, b, 2.5, 7.25) * 8);
        }
        printf(" %d\n", lowest(n[i]));
    }
    for (int i = 0; i < rows; i++)
        for (int k = 0; k < rows; k++)
            printf("%d%d%d%d ", bytes(t[i], t[k]), text(t[i], t[k]), limits(t[i]), signedLimits((const signed char *)t[k]));
    printf("\n%d %d %d %lu\n", count(9), count(1), count(0), sum);
    return 0;
}
