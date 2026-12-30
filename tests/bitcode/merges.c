#include <stdio.h>

int level = -40;
unsigned mark = 95;
long far = 81;
volatile int seen;

/* A short number that every round writes and reads with its sign. */
__attribute__((noinline)) static int rounds(short last, int n) {
    int sum = 0;
    for (int i = 0; i < n; i++) {
        unsigned found = (signed char)last != (level | last);
        last = (short)((unsigned)i >> 1) < (short)(found ^ 1);
        sum = sum * 3 + last;
    }
    return sum + last;
}

/* The same with a product of the old number between the write and the next round. */
__attribute__((noinline)) static long folded(signed char last, int n) {
    long sum = 0;
    for (int i = 0; i < n; i++) {
        sum += (long)last * i;
        last = (signed char)(last * 7 + i);
        mark &= last;
    }
    return sum ^ last;
}

/* The lower half of a number goes one way while the whole one is still in use. */
__attribute__((noinline)) static unsigned halves(unsigned n) {
    long whole = far;
    unsigned part = (unsigned)whole;
    do {
        seen = whole < part;
        part = part * 5 + n;
    } while (part < 9000);
    return part;
}

/* One sum of 16 bits goes on in two sizes. */
__attribute__((noinline)) static unsigned doubled(unsigned short low, int n) {
    unsigned whole = 1;
    do {
        if (n & 1) {
            low += low < 1000;
            whole = low;
        } else {
            whole = whole * 9 + low;
        }
        far ^= whole;
    } while (--n > 0);
    return whole * 3 + low;
}

__attribute__((noinline)) static long swapped(long a, long b, int n) {
    while (n-- > 0) {
        long old = a;
        a = b;
        b = old - b;
    }
    return a * 1000 + b;
}

int main(void) {
    printf("%d %d %d\n", rounds(-1, 7), rounds(300, 1), rounds(4, 30));
    printf("%ld %ld %u\n", folded(3, 9), folded(-100, 40), mark);
    far += 5L << 32;
    printf("%u %d\n", halves(1), seen);
    far -= 10L << 32;
    printf("%u %d\n", halves(2), seen);
    printf("%u %u %u\n", doubled(5, 1), doubled(999, 4), doubled(65535, 7));
    printf("%ld %ld\n", swapped(13, 8, 5), swapped(-4, 9, 0));
    return 0;
}
