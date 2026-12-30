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

int main(void) {
    printf("%d\n", offsets((unsigned char[]){0, 1, 2, 1, 0, 0, 3}));
    printf("%ld %ld\n", list(5), list(1000));
    printf("%d %d %d\n", shaped(3, 4), shaped(1, 1), shaped(40, 70));
    printf("%d %d %d\n", aligned(5), aligned(63), aligned(4000));
    return 0;
}
