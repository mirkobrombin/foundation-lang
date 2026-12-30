#include <stdint.h>
#include <stdio.h>

#define HIDDEN __attribute__((noinline)) static

/* Choices between a few numbers, which need no table. */
HIDDEN int two(int v) { switch (v) { case 0: return 7; case 1: return 5; default: return v; } }
HIDDEN int three(int v) { switch (v) { case 0: return v + 7; case 1: return v * 5; case 2: return v - 9; default: return 1; } }
HIDDEN int apart(int v) { switch (v) { case -3: return v + 7; case 0: return 4; case 90: return v - 9; default: return 1; } }
HIDDEN int edges(unsigned v) { switch (v) { case 0: return 3; case 0xffffffffu: return 4; default: return 1; } }
HIDDEN int upper(unsigned v) { switch (v) { case 0xfffffffeu: return 3; case 0xffffffffu: return 4; default: return 1; } }
HIDDEN int small(signed char v) { switch (v) { case -128: return 3; case 127: return 4; case -1: return 5; default: return 1; } }
HIDDEN int wide(int64_t v) {
    switch (v) { case INT64_MIN: return 3; case INT64_MAX: return 4; case 1ll << 40: return 5; default: return 1; }
}
HIDDEN int rows(unsigned v) {
    switch (v) { case 3: case 4: case 5: return 3; case 6: return 4; case 9: case 10: return 5; default: return 1; }
}
HIDDEN int same(int v) { switch (v) { case 4: return 3; case 5: return 9; case 8: return 3; default: return 1; } }

/* More of them, with a table and with holes that forbid one. */
HIDDEN int many(int v) {
    switch (v) {
    case 0: return 3; case 1: return 8; case 2: return 1; case 3: return 9; case 4: return 2; case 5: return 6; case 6: return 7;
    default: return 0;
    }
}
HIDDEN int thin(int v) {
    switch (v) {
    case 0: return 3; case 100: return 8; case 2000: return 1; case 30000: return 9; case 400000: return 2; case -5: return 6;
    default: return 0;
    }
}

/* The number is used behind the choice, and the choice is in a loop. */
HIDDEN int again(const signed char *text, int count) {
    int state = 0, sum = 0;
    for (int i = 0; i < count; i++) {
        switch (state) {
        case 0: state = text[i] & 3; sum += state; break;
        case 1: state = 2; sum ^= text[i]; break;
        case 2: state = text[i] > 0 ? 0 : 3; sum += 11; break;
        default: state = 0; sum *= 3; sum &= 0xffff;
        }
    }
    return sum * 4 + state;
}

/* Two choices for one number, one behind the other. */
HIDDEN int after(int v, int w) {
    int found = 0;
    switch (v) { case 1: found = w; break; case 2: found = w + 1; break; }
    if (v == 2) found *= 3;
    switch (v) { case 2: found += 5; break; case 3: found += 6; break; case 4: found += 7; break; }
    return found;
}

int main(void) {
    static const int numbers[] = {-129, -128, -127, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 89, 90, 91, 99, 100, 101,
                                  126, 127, 128, 1999, 2000, 2001, 29999, 30000, 30001, 399999, 400000, 400001, 2147483647, -2147483647 - 1};
    const int count = sizeof(numbers) / sizeof(numbers[0]);
    for (int i = 0; i < count; i++) {
        const int v = numbers[i];
        printf("%d: %d %d %d %d %d %d %d %d ", v, two(v), three(v), apart(v), edges((unsigned)v), upper((unsigned)v),
               small((signed char)v), rows((unsigned)v), same(v));
        printf("%d %d %d %d\n", many(v), thin(v), after(v, i), wide(v));
    }
    printf("%d %d %d %d %d\n", wide(INT64_MIN), wide(INT64_MAX), wide(1ll << 40), wide((1ll << 40) + 1), wide(INT64_MIN + 1));
    signed char text[64];
    for (int i = 0; i < 64; i++) text[i] = (signed char)(i * 37 + 11);
    for (int i = 0; i < 64; i += 7) printf("%d ", again(text, i));
    printf("\n");
    return 0;
}
