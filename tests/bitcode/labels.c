/* Jumps to addresses of labels: tables of addresses and of distances, addresses in variables,
   in memory and in arguments, one jump and many, in loops and in calls of the function itself. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static long seen;

/* An interpreter: every operation jumps to the next one. */
static long run(const unsigned char *code, long a) {
    static const void *const table[] = {&&stop, &&add, &&twice, &&less, &&back, &&call, &&store};
    long memory[4] = {1, 2, 3, 4};
    const unsigned char *p = code;
    long steps = 0;
#define NEXT goto *table[*p++]
    NEXT;
add:
    a += *p++;
    steps++;
    NEXT;
twice:
    a = (long)((unsigned long)a * 2);
    steps++;
    NEXT;
less:
    a -= memory[*p++ & 3];
    NEXT;
back:
    steps++;
    if (steps < 40) p = code;
    NEXT;
call:
    if (steps < 3) a += run(code + 1, a & 15);
    NEXT;
store:
    memory[a & 3] += a & 7;
    seen += memory[1];
    NEXT;
stop:
    return a + memory[0] * 3 + steps;
}

/* Distances from the first label. */
static int near(int n) {
    static const int table[] = {&&one - &&one, &&two - &&one, &&three - &&one};
    int sum = 0;
again:
    goto *(&&one + table[(unsigned)n % 3]);
one:
    sum += 1;
    n--;
    if (n > 0) goto again;
    return sum;
two:
    sum += 10;
    n -= 2;
    if (n > 0) goto again;
    return sum;
three:
    sum *= 3;
    n -= 1;
    goto again;
}

/* An address that a variable and memory hold for a while. */
static int kept(int n) {
    void *after = &&last;
    void *places[3];
    int sum = 0;
    places[0] = &&first;
    places[1] = &&second;
    places[2] = after;
    for (int i = 0; i < n; i++) {
        after = places[(i * 7 + n) % 3];
        goto *after;
    first:
        sum += i;
        continue;
    second:
        sum ^= 21;
        places[2] = i > 5 ? &&first : &&last;
        continue;
    last:
        sum += 100;
        places[i % 2] = after;
    }
    return sum;
}

/* The program looks at the addresses themselves. */
static int compared(int n) {
    void *way = n > 3 ? &&large : &&small;
    int same = way == &&large;
    if (way != NULL) same += 2;
    goto *way;
large:
    return same * 10 + 1;
small:
    return same * 10 + 2;
}

/* The caller gives the address back that it got from the function. */
static uintptr_t leave(int ask, uintptr_t to, int n) {
    static uintptr_t inside[2];
    if (ask) {
        inside[0] = (uintptr_t)&&even;
        inside[1] = (uintptr_t)&&odd;
        return inside[n & 1];
    }
    goto *(void *)to;
even:
    return (uintptr_t)n * 2;
odd:
    return (uintptr_t)n * 2 + 1000;
}

/* Only one label. */
static int single(int n) {
    void *way = &&only;
    if (n) goto *way;
    n = 5;
only:
    return n + 1;
}

/* Floats and many values stay alive over the jumps. */
static double mixed(const char *text, double x) {
    static const void *const table[4] = {&&a, &&b, &&c, &&d};
    double y = 1, z = 0.5;
    long i = 0, j = 1, k = 2, l = 3, m = 4;
    goto *table[*text++ & 3];
a:
    y += x * i;
    i += j;
    goto *table[*text++ & 3];
b:
    z = z * 0.5 + y;
    j = (j + k) & 1023;
    goto *table[*text++ & 3];
c:
    x -= z;
    k ^= l;
    l += m;
    m = i & 31;
    if (*text) goto *table[*text++ & 3];
d:
    if (*text) goto *table[*text++ & 3];
    return x + y + z + i + j + k + l + m;
}

int main(void) {
    const unsigned char one[] = {1, 5, 2, 3, 1, 5, 6, 4, 0, 0, 0};
    const unsigned char two[] = {2, 1, 9, 6, 3, 2, 3, 7, 4, 0};
    printf("%ld %ld %ld\n", run(one, 7), run(two, 11), seen);
    for (int i = 0; i < 9; i++) printf("%d %d ", near(i), kept(i * 3));
    printf("\n%d %d\n", compared(2), compared(9));
    for (int i = 4; i < 8; i++) {
        uintptr_t to = leave(1, 0, i);
        printf("%lu ", (unsigned long)leave(0, to, i));
    }
    printf("\n%d %d\n", single(0), single(4));
    printf("%.6f %.6f\n", mixed("abcabdacbbacadc", 1.5), mixed("dac", 2));
    return 0;
}
