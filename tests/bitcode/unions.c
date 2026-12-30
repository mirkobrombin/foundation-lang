#include <stdio.h>
#include <string.h>

/* Records whose bytes are read and written in pieces of several sizes. */
typedef union { int whole; double real; void *place; unsigned char bytes[8]; float half[2]; } word;
typedef struct { word word; long tag; } value;
typedef struct { int x, y; } pair;

static value integer(int number) {
    value made;
    made.word.whole = number;
    made.tag = 0;
    return made;
}

static value real(double number) {
    value made = {0};
    made.word.real = number;
    made.tag = 7;
    return made;
}

static double number(value from) { return from.tag ? from.word.real : from.word.whole; }

static value add(value left, value right) {
    if (left.tag == 0 && right.tag == 0) { return integer(left.word.whole + right.word.whole); }
    return real(number(left) + number(right));
}

__attribute__((noinline)) value total(const value *values, int count) {
    value sum = integer(0);
    for (int i = 0; i < count; i++) { sum = add(sum, values[i & 3]); }
    return sum;
}

static pair turned(int x, int y) {
    pair made = {y, x};
    return made;
}

__attribute__((noinline)) long walk(int count) {
    pair at = turned(1, -2);
    long sum = 0;
    for (int i = 0; i < count; i++) {
        at = turned(at.x + i, at.y);
        sum = sum * 3 + at.x - (long)at.y;
    }
    return sum;
}

/* The other bytes keep what they held. */
__attribute__((noinline)) unsigned long patch(unsigned long given, int byte, float half) {
    word made;
    memcpy(&made, &given, 8);
    for (int i = 0; i < 3; i++) {
        made.bytes[5] = (unsigned char)(byte + made.bytes[2]);
        if (byte & 1) { made.bytes[0] = 0; } else { memset(&made.bytes[6], 0, 2); }
        byte += made.bytes[7];
    }
    if (byte > 100) { made.half[1] = half; }
    memcpy(&given, &made, 8);
    return given;
}

__attribute__((noinline)) int filled(int byte) {
    word made;
    memset(&made, byte, 8);
    made.bytes[3] = 1;
    return made.whole;
}

int main(void) {
    value values[4] = {integer(1), integer(-5), integer(9), integer(40)};
    printf("%g\n", number(total(values, 11)));
    values[2] = real(0.5);
    printf("%g %ld\n", number(total(values, 11)), walk(9));
    printf("%lx %lx\n", patch(0x1122334455667788, 5, 1.5f), patch(0xf0e1d2c3b4a59687, 4, 2.5f));
    printf("%d %d\n", filled(0), filled(255));
    return 0;
}
