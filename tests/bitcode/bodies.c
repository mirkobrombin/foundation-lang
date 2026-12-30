// Functions whose bodies can go into their callers, and some that need a frame of their own.
#include <alloca.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>

typedef struct { int left, right; } Pair;
typedef struct { double weight; long count; } Mixed;
typedef struct { long first; double second; short third; char text[5]; } Large;

static long pick(long kind, long a, long b) {
    switch (kind & 3) {
    case 0: return a;
    case 1: return b;
    case 2: return a ^ b;
    }
    return a - (b & 255);
}

static int sign(long number) {
    if (number < 0) return -1;
    if (number > 0) return 1;
    return 0;
}

static void change(long *place, long number) {
    if (place) *place ^= number;
}

static long both(long a, long b) {
    long result = a;
    change(&result, b);
    change(0, b);
    return result;
}

__attribute__((always_inline)) static inline long total(const long *from, int count, int step) {
    long result = 0;
    for (int i = 0; i < count; i += step) {
        if (from[i] == 77) continue;
        result = result * 3 + from[i];
    }
    return result;
}

static long table(int kind) {
    static const short numbers[8] = {1, -2, 3, -4, 500, -600, 7, 0};
    static const struct { char a; int b[2]; } record = {3, {40, -50}};
    static const char letters[] = "place";
    return numbers[kind & 7] + numbers[2] + record.b[1] * record.a + letters[1];
}

static long product(long number) { return number <= 1 ? 1 : number * product(number - 1); }

static int odd(int number);
static int even(int number) { return number == 0 ? 1 : odd(number - 1); }
static int odd(int number) { return number == 0 ? 0 : even(number - 1); }

static long room(int count) {
    long *numbers = alloca((count + 1) * sizeof(long));
    for (int i = 0; i <= count; i++) numbers[i] = i * 3;
    return total(numbers, count + 1, 1);
}

static long several(int count, ...) {
    va_list list;
    va_start(list, count);
    long result = 0;
    while (count-- > 0) result = result * 5 + va_arg(list, int);
    va_end(list);
    return result;
}

static jmp_buf back;
static void leave(int kind) { if (kind & 1) longjmp(back, 3); }
static long tries(int kind) {
    volatile long result = 5;
    if (setjmp(back)) return result + 1;
    result = 9;
    leave(kind);
    return result;
}

static Pair pair(int a, int b) {
    Pair result = {b, a};
    if (a > b) return result;
    result.left ^= 1;
    return result;
}

static Mixed mixed(double weight, long count) {
    Mixed result = {weight * 2, count};
    return result;
}

static Large large(long number) {
    Large result = {number, number & 7, 1, "x"};
    result.text[4] = (char)number;
    return result;
}

static long takes(Large record, int kind) { return record.first + record.text[kind & 4] + (long)record.second; }

static long records(int a, int b) {
    Pair first = pair(a, b);
    Mixed second = mixed(a, b);
    Large third = large(b);
    return first.left * 3 + first.right + (long)second.weight + second.count + takes(third, a);
}

static int half(int number) { return number / 2; }
static int next(int number) { return number + 1; }
static long apply(int (*function)(int), int number) { return function(number) + 1L; }

static long state(void) {
    static long calls;
    static long seen[4];
    seen[calls & 3] += calls;
    return seen[calls++ & 3];
}

// The storage of a body in a loop starts new in every round.
static long rounds(int count, long start) {
    long result = start;
    for (int i = 0; i < count; i++) {
        long before = result;
        for (int k = 0; k < 3; k++) {
            long part;
            if (k) part = before; else part = i;
            before = both(before, part + k);
        }
        result = pick(i, result, before);
    }
    return result;
}

__attribute__((noinline)) static long alone(long number) { return both(number, 5) + sign(number); }

static float shrink(float number, int times) {
    while (times-- > 0) number = number * 0.5f + 1;
    return number;
}

static _Bool any(signed char a, unsigned short b) { return a > 3 || b < 9; }

static __int128 wide(long a, long b) { return (__int128)a * b; }

static void fails(int kind) {
    if (kind != 12345) return;
    printf("never\n");
    __builtin_unreachable();
}

// Records that come apart: copies of the whole, of a part, zeros, and bytes that nobody names.
typedef struct { Pair pair; unsigned char kind; double weight; Mixed mixed; char text[6]; short last; } Nested;
typedef union { double number; unsigned long bits; unsigned int halves[2]; } Bits;
static Nested kept[3];

static Nested nested(int a, double b) {
    Nested result = {{a, a + 1}, (unsigned char)a, b, {b / 2, a}, "word", -7};
    return result;
}

static long parts(int a, int turn) {
    Nested one = nested(a, a * 0.5), two = {0}, three;
    if (turn & 1) two = one;
    two.pair.left ^= 5;
    three = two;
    three.mixed = one.mixed;
    three.text[2]++;
    kept[(turn & 7) % 3] = three;
    Nested four = kept[(turn + 1 & 7) % 3];
    Bits bits = {four.weight + 1};
    long result = three.pair.left + three.pair.right * 3 + three.kind + three.text[2] + three.last;
    result = result * 31 + (long)(four.mixed.weight * 8) + four.mixed.count + four.text[0];
    long small[3] = {a, turn};
    small[2] = small[0] * small[1];
    return result * 7 + (long)(bits.bits >> 40) + bits.halves[1] + small[2] + (long)three.weight;
}

static int swapped(Pair pair) {
    Pair other = {pair.right, pair.left};
    Pair *place = pair.left > 2 ? &other : &pair;
    place->left += 3;
    return other.left * 5 + pair.left;
}

long shown(int a, long b) {
    long numbers[5] = {a, b, 4, 77, -6};
    fails(a);
    return total(numbers, 5, 2) + pick(3, a, b) + product(a & 7) + even(a & 15);
}

int main(void) {
    for (int i = -3; i < 6; i++) {
        long b = i * 1000003L;
        printf("%ld %ld %d %ld %ld\n", shown(i, b), pick(i, i, b), sign(b), both(i, b), table(i));
        printf("%ld %ld %ld %ld\n", table(4), room(i & 7), several(3, i, 2, 9), tries(i));
        printf("%ld %ld %ld %ld\n", records(i, 2), apply(half, i), apply(next, i), state());
        printf("%ld %ld %.4f %d ", rounds(i & 7, b), alone(b), shrink(i, i & 3), any(i, i * 40));
        printf("%ld ", (long)(wide(b * b, b) >> 64));
        printf("%ld %d\n", parts(i, i + 3), swapped(pair(i, 2)));
    }
    return 0;
}
