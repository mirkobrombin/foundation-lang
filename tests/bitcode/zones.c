/* Loops in functions with much more code around them: numbers of every kind that leave a loop by
   its end or from its middle, some of them in each other's place. */
#include <stdio.h>
#include <stdlib.h>

static double table[64];
static long words[64];

#define SAY(n) if (mode == n) { printf("way %d %ld %g\n", n, count * n, sum + n); count ^= n; sum -= n; }
#define SOME(n) SAY(n) SAY(n + 1) SAY(n + 2) SAY(n + 3) SAY(n + 4) SAY(n + 5) SAY(n + 6) SAY(n + 7)

__attribute__((noinline)) static double turn(int mode, int size, double first, double second, long count) {
    double sum = 0;
    SOME(1)
    SOME(9)
    for (int i = 0; i < size; i++) {
        double next = first * 0.5 + table[i & 63];
        first = second;
        second = next;
        count += words[i & 63] ^ i;
        if (next > 900) { sum = first; first = next; break; }
        if (count == mode) { sum = second - first; count = i; goto out; }
    }
    sum += first - second;
out:
    SOME(20)
    SOME(28)
    return sum + first * 3 + second + (double)count;
}

__attribute__((noinline)) static long swap(int mode, int size, long left, long right) {
    long count = 0;
    float sum = 1;
    SOME(1)
    SOME(9)
    for (int i = 0; i < size; i++) {
        long kept = left;
        left = right + words[i & 63];
        right = kept;
        sum = sum * 1.25f + (float)i;
        for (int k = i; k < size; k += 3) {
            if (words[k & 63] == left) { count += k; goto out; }
            count += words[k & 63] & right;
        }
    }
    left ^= count;
out:
    SOME(20)
    SOME(28)
    printf("%g ", sum);
    return left * 7 - right * 5 + count;
}

__attribute__((noinline)) static double rounds(int mode, double first, double second, long count) {
    double sum = 0.5;
    SOME(1)
    SOME(9)
    /* So few rounds that they can be written out. */
    for (int i = 0; i < 4; i++) {
        double kept = first;
        first = second * 0.5 + table[i];
        second = kept;
        count = count * 3 + words[i];
        sum += first;
    }
    SOME(20)
    for (int i = 3; i > 0; i--) {
        sum = first - sum * table[i];
        if (count & i) { count += i; }
    }
    SOME(28)
    return sum + first * 3 + second + (double)count;
}

int main(void) {
    for (int i = 0; i < 64; i++) {
        table[i] = i * 1.5 - 20;
        words[i] = i * 37 % 41 - 11;
    }
    for (int mode = 0; mode < 40; mode += 3) {
        for (int size = 0; size < 90; size += 11) {
            printf("%g %ld\n", turn(mode, size, mode * 0.25, size - 3.5, mode - size), swap(mode, size, mode, size));
            printf("%g\n", rounds(mode, size * 0.5, mode, size - 7));
            printf("%g\n", turn(mode, size, 1e4 * (mode & 1), 2, 5));
        }
    }
    return 0;
}
