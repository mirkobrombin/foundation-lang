/* Variables of the program, read and changed where they are. */
#include <stdio.h>

#define KEEP __attribute__((noinline))

static unsigned char byte = 3;
static unsigned short half = 500;
static unsigned word = 70000;
static unsigned long wide = 1ul << 40;
static signed char low = -3;
static double real = 1.5;
static float small = 0.25f;
static struct { char a; int b; long c; char text[8]; } parts = {1, 2, 3, "parts"};
static int table[64];
static int *link = &table[7];
int shared = 11;
static _Thread_local int own = 5;
static volatile int watched = 9;
extern char **environ;

static KEEP void store(void) {
    byte = 200; half = 60000; word = 0x7fffffff; wide = 0xffffffff80000000ul; low = -128;
    parts.a = 9; parts.b = -5; parts.c = 0x123456789abcdefl; parts.text[6] = 'x'; table[63] = -1; real = 0; shared = 12;
}
static KEEP int compare(void) {
    int r = 0;
    if (byte == 200) r |= 1;
    if (half > 59999) r |= 2;
    if (word == 0x7fffffff) r |= 4;
    if (wide == 0xffffffff80000000ul) r |= 8;
    if (low < -127) r |= 16;
    if (parts.c > 0x7fffffff) r |= 32;
    if (parts.b == -5) r |= 64;
    if (table[63] < 0) r |= 128;
    if (shared != 12) r |= 256;
    if (watched == 9) r |= 512;
    return r;
}
static KEEP void change(int n) {
    byte += 1; half ^= 0x1234; word += 1000; wide -= 5; low |= 1; parts.b += n; parts.c ^= n; table[63] -= n;
    shared &= ~n; own += n; word += n; half -= (unsigned short)n; byte ^= (unsigned char)n; wide += 0x12345;
}
static KEEP long use(long n) {
    n += wide; n ^= parts.c; n -= table[63]; n += word; n |= half; n += low; n &= ~(long)byte; n += *link; n += own;
    return n + (long)(real * 4 + small * 8);
}
static KEEP long loop(int n) {
    long sum = 0;
    for (int i = 0; i < n; i++) { table[i & 63] += i; sum += table[(i * 7) & 63] + byte; word++; if (sum > 100000) wide--; }
    return sum;
}
struct reader { const char *next; unsigned left; unsigned long done; };
static KEEP int take(struct reader *r) {
    if (r->left == 0) return -1;
    r->left--; r->done++;
    return *r->next++;
}
static KEEP int *place(int i) { return i ? &table[i] : &shared; }

int main(void) {
    struct reader r = {"moved on", 8, 0};
    for (int c; (c = take(&r)) >= 0;) printf("%c%u%lu ", c, r.left, r.done);
    store();
    printf("%d\n", compare());
    for (int i = 0; i < 5; i++) { change(i * 37 + 1); printf("%d %ld %ld\n", compare(), use(i), loop(i * 50)); real += 1.25; small *= 2; link++; }
    printf("%u %u %u %lu %d %g %g\n", byte, half, word, wide, low, real, small);
    printf("%d %d %ld %s %d %d %d %d %d\n", parts.a, parts.b, parts.c, parts.text, *place(0), *place(63), own, watched, environ != 0);
    return 0;
}
