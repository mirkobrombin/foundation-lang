#include <stdio.h>
#include <string.h>

#define HIDDEN __attribute__((noinline)) static

static int calls;

HIDDEN int work(int value) { return calls += value & 7, value * 3 - 1; }

/* A number that only some ways out of the function need. */
HIDDEN int status(const int *list, int count) {
    int found = 0;
    const int first = work(list[0]);
    const int second = work(list[1]);
    if (first == second) return found;
    if (count > 2) found = work(first + second);
    return found;
}
HIDDEN int never(int v) {
    int found = 41;
    if (work(v) > 5) found = work(v + 1);
    else found = work(v + 2);
    return found;
}
HIDDEN int chosen(int kind, int a, int b) {
    int found = 0;
    const int left = work(a), right = work(b);
    if (left != 5 || right != 8) {
        switch (kind) {
        case 0: found = work(left + right); break;
        case 1: found = work(left - right); break;
        case 2: found = work(left ^ right); break;
        }
    }
    return found;
}

/* A loop starts from it, so it stays in front of that. */
HIDDEN int counted(const char *text) {
    int count = 0;
    work((int)strlen(text));
    while (*text) count += *text++ == 'a';
    return count;
}

/* One that is read on both sides, one that is given back again, and one that a loop resets. */
HIDDEN int both(int a) {
    int one = 1000;
    const int left = work(a);
    if (left & 1) return work(one) + one;
    work(left);
    return left - one;
}
HIDDEN int twice(int a, int *out) {
    int state = 3, other = 9;
    if (work(a) & 1) { *out = state; state = 4; }
    work(state);
    if (a & 2) *out += other;
    return state * 10 + other;
}
HIDDEN int rounds(int count) {
    int sum = 0;
    for (int i = 0; i < count; i++) {
        int flag = 0;
        const int value = work(i);
        if (value % 3 == 0) flag = 2;
        if (value % 5 == 0) flag = work(flag);
        sum = sum * 2 % 10007 + flag;
    }
    return sum;
}

/* Texts and long numbers move like small ones. */
HIDDEN const char *named(int a) {
    const char *text = "none";
    if (work(a) & 1) text = "odd";
    if (work(a + 1) > 50) return text;
    return a & 4 ? "four" : text;
}
HIDDEN long wide(int a) {
    long value = 0x123456789abcdefL;
    if (work(a) > 20) value = work(a - 3);
    work(1);
    return value;
}

int main(void) {
    int list[3], out = 0;
    for (int i = -3; i < 30; i++) {
        list[0] = i, list[1] = i & 3 ? i * 5 : i, list[2] = 1;
        printf("%d %d %d ", status(list, i & 7), status(list, 1), never(i));
        printf("%d %d %d ", chosen(i & 3, i, i + 1), chosen(1, 2, 3), both(i));
        printf("%d %d %d ", twice(i, &out), out, rounds(i));
        printf("%s %lx %d\n", named(i), (unsigned long)wide(i), calls);
    }
    printf("%d %d\n", counted("banana"), counted(""));
    return 0;
}
