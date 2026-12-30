/* computed jumps with offsets, storage taken in a loop, large alignments */
#include <alloca.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define NOINLINE __attribute__((noinline)) static

NOINLINE int offsets(const unsigned char *p) {
    static const int to[] = {&&add - &&add, &&twice - &&add, &&less - &&add, &&end - &&add};
    int s = 1;
    goto *(&&add + to[*p++]);
add:
    s += 5;
    goto *(&&add + to[*p++]);
twice:
    s *= 2;
    goto *(&&add + to[*p++]);
less:
    s -= 3;
    goto *(&&add + to[*p++]);
end:
    return s;
}

struct node {
    struct node *next;
    int value;
};

NOINLINE long list(int n) {
    struct node *top = 0;
    for (int i = 0; i < n; i++) {
        struct node *x = alloca(sizeof *x);
        x->next = top;
        x->value = i * 3;
        top = x;
    }
    long s = 0;
    for (; top; top = top->next) s = s * 7 + top->value;
    return s;
}

NOINLINE int shaped(int n, int m) {
    int a[n][m];
    for (int i = 0; i < n; i++) for (int k = 0; k < m; k++) a[i][k] = i * k - n;
    int s = sizeof a;
    for (int i = 0; i < n; i++) s += a[i][m - 1];
    return s;
}

NOINLINE int aligned(int n) {
    char a[n] __attribute__((aligned(64)));
    _Alignas(128) char b[40];
    memset(a, 1, n);
    memset(b, 2, 40);
    return ((uintptr_t)a % 64 + (uintptr_t)b % 128) * 1000 + a[n - 1] + b[39];
}

NOINLINE int resumes(int n) {
    void *at = 0;
    int s = 0;
again:
    if (at) goto *at;
    for (int i = 0; i < n; i++) {
        at = i % 2 ? &&odd : &&even;
        goto again;
    odd:
        s += i;
        continue;
    even:
        s -= 2 * i;
    }
    return s;
}

struct work { int done, most, kind; };

NOINLINE int more(struct work *w) { return ++w->kind < 4; }

NOINLINE unsigned following(unsigned n) { return n < 5 ? n + 1 : 0; }

NOINLINE void doing(struct work *w) { w->done++; }

NOINLINE int full(struct work *w) { return w->done >= w->most; }

/* The return inside is a way out of both loops. */
NOINLINE void leaves(struct work *w) {
    while (more(w)) {
        unsigned n = 0;
        for (;;) {
            n = following(n);
            if (n == 0) break;
            doing(w);
            if (full(w)) return;
        }
    }
}

/* The same with three loops, and with code in front of the return. */
NOINLINE int leaves_more(struct work *w, int often) {
    int rounds = 0;
    while (more(w)) {
        unsigned n = 0;
        while ((n = following(n)) != 0) {
            int again = often;
            do {
                doing(w);
                rounds++;
                if (full(w)) {
                    w->kind = -1;
                    return -rounds;
                }
            } while (--again > 0);
        }
    }
    return rounds;
}

int main(void) {
    printf("%d\n", offsets((unsigned char[]){0, 1, 2, 1, 0, 0, 3}));
    printf("%ld %ld\n", list(5), list(1000));
    printf("%d %d %d\n", shaped(3, 4), shaped(1, 1), shaped(40, 70));
    printf("%d %d %d\n", aligned(5), aligned(63), aligned(4000));
    for (int i = 1; i < 40; i += 3) {
        struct work one = {0, i, 0}, two = {0, i, 0};
        leaves(&one);
        int rounds = leaves_more(&two, i % 4);
        printf("%d %d %d %d %d\n", one.done, one.kind, rounds, two.done, two.kind);
    }
    return 0;
}
