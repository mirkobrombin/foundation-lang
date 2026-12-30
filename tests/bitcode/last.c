#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define HIDDEN __attribute__((noinline)) static

HIDDEN int add(int a, int b) { return a * 3 + b; }
HIDDEN double scale(double a, int b) { return a * b + 0.5; }
HIDDEN unsigned char low(int a) { return (unsigned char)(a * 7); }
HIDDEN void note(int *place, int value) { *place += value; }
HIDDEN long eight(long a, long b, long c, long d, long e, long f, long g, long h) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h;
}
HIDDEN int sum(const int *values, int count) {
    int total = 0;
    for (int i = 0; i < count; i++) total = total * 5 + values[i];
    return total;
}
HIDDEN int listed(int count, ...) {
    va_list list;
    va_start(list, count);
    int total = 0;
    for (int i = 0; i < count; i++) total = total * 7 + va_arg(list, int);
    va_end(list);
    return total;
}

/* The last call takes the place of the function. */
HIDDEN int swapped(int a, int b) { return add(b, a); }
HIDDEN int rotated(int a, int b, int c) { return add(c + b, a - b) == 5 ? swapped(c, a) : add(b, c); }
HIDDEN double turned(int a, double b) { return scale(b + a, a); }
HIDDEN void noted(int *place, int value) {
    if (value < 0) return;
    note(place, value + 1);
}
HIDDEN int behind(int (*work)(int, int), int a, int b) { return work(b, a); }
HIDDEN int chosen(int (*const *table)(int, int), int which, int a) { return table[which](a, which); }
HIDDEN int other(int a) { return a < 3 ? listed(3, a, a + 1, a + 2) : listed(2, a, 9); }

/* These have to come back. */
HIDDEN int widened(int a) { return low(a); }
HIDDEN long longer(int a, int b) { return add(a, b); }
HIDDEN int local(int a) {
    int values[4] = {a, a + 1, a * 2, 7};
    return sum(values, 4);
}
HIDDEN int one(int a) {
    int value = a;
    note(&value, 3);
    return add(value, a);
}
HIDDEN int given(int a, int b) { return sum(&a, 1) + sum(&b, 1); }
HIDDEN int own(int a) { return sum(&a, 1); }
HIDDEN long stacked(long a, long b) { return eight(b, a, 1, 2, 3, a, b, 9); }
HIDDEN long taken(long a, long b, long c, long d, long e, long f, long g, long h) {
    return eight(h, g, f, e, d, c, b, a);
}
HIDDEN long fewer(long a, long b, long c, long d, long e, long f, long g, long h) {
    return add((int)(a + g), (int)(h + b + c + d + e + f));
}
HIDDEN int grown(int count) {
    int values[count];
    for (int i = 0; i < count; i++) values[i] = i * count;
    return sum(values, count);
}
HIDDEN int used(int a, int b) {
    const int found = add(a, b);
    return found + b;
}

HIDDEN int even(unsigned n);
HIDDEN int odd(unsigned n) { return n == 0 ? 0 : even(n - 1); }
HIDDEN int even(unsigned n) { return n == 0 ? 1 : odd(n - 1); }

struct pair {
    long first, second;
};
struct large {
    long words[5];
};
HIDDEN struct pair both(long a) { return (struct pair){a, a * 2}; }
HIDDEN struct pair passed(long a) { return both(a + 1); }
HIDDEN struct large many(long a) { return (struct large){{a, a + 1, a + 2, a + 3, a + 4}}; }
HIDDEN struct large handed(long a) { return many(a * 2); }
HIDDEN long whole(struct large value) { return value.words[0] * 3 + value.words[4]; }
HIDDEN long held(struct large value) { return whole(value); }

/* Values that live over other calls stay in registers that the last call gives back. */
HIDDEN int busy(int a, int b, int c, int d) {
    int total = add(a, b);
    total += add(c, d);
    total ^= add(b, c);
    if (total & 1) return add(total, a * b);
    total += add(d, a) + c;
    return add(total + a, b + c * d);
}

/* Early ways out in front of the frame. */
HIDDEN int early(const unsigned char *a, const unsigned char *b, const unsigned short *more, int n) {
    unsigned char x = *a++, y = *b++;
    if (x != y) return x > y;
    x = *a++, y = *b++;
    if (x != y) return x > y;
    x = *a++, y = *b++;
    if (x != y) return x < y ? 2 : 3;
    for (int k = 0; k < n; k++) {
        x = *a++, y = *b++;
        if (x != y) return x > y;
        if (more[k] != more[k + 1]) return more[k] > more[k + 1] ? 5 : 6;
    }
    return add(n, a[-1]);
}

int main(void) {
    int place = 0;
    int (*const table[])(int, int) = {add, swapped, used};
    for (int i = -3; i < 12; i++) {
        noted(&place, i);
        printf("%d %d %g %d %d %d", swapped(i, 2), rotated(i, 3, 5), turned(i, 0.25), place, behind(add, i, 4), chosen(table, (i + 3) % 3, i));
        printf(" %d %d %ld %d %d %d %d %ld", other(i), widened(i), longer(i, -9), local(i), one(i), given(i, 4), own(i), stacked(i, 6));
        printf(" %ld %ld %d %d %d", taken(i, 1, 2, 3, 4, 5, 6, 7), fewer(i, 1, 2, 3, 4, 5, 6, 7), i > 0 ? grown(i) : 0, used(i, 8), even((unsigned)(i + 3) * 1000));
        const struct pair two = passed(i);
        const struct large five = handed(i);
        printf(" %ld %ld %ld %ld %d\n", two.first, two.second, five.words[4], held(five), busy(i, 2, i * 3, 7));
    }
    const unsigned short more[] = {4, 4, 4, 9, 4, 70, 60};
    const char *texts[] = {"abcdefghij", "abcdefghij", "abcdefghik", "abd", "ab\xff", "zz", "abcdeffhij", ""};
    unsigned char left[16], right[16];
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++) {
            memset(left, 0, 16), memset(right, 0, 16);
            strcpy((char *)left, texts[i]), strcpy((char *)right, texts[j]);
            printf("%d", early(left, right, more, 6)), printf("%d ", early(left, right, more + 1, 2));
        }
    puts("");
    return 0;
}
