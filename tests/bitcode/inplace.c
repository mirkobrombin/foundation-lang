#include <stdio.h>

#define HIDDEN __attribute__((noinline)) static
#define ROT(x,b) (((x) << (b)) | ((x) >> (64 - (b))))

/* Words that change where they are in memory. */
typedef unsigned long u;
typedef struct {
    u v0, v1, v2, v3;
    unsigned n;
    char *w;
} S;

HIDDEN void straight(S *H) {
    H->v0 += H->v1;
    H->v1 = ROT(H->v1, 13);
    H->v1 ^= H->v0;
    H->v0 = ROT(H->v0, 32);
    H->v2 += H->v3;
    H->v3 = ROT(H->v3, 16);
    H->v3 ^= H->v2;
}

HIDDEN void rounds(S *H, int k) {
    for (int i = 0; i < k; i++) {
        H->v0 += H->v1;
        H->v1 = ROT(H->v1, 13);
        H->v1 ^= H->v0;
        H->v0 = ROT(H->v0, 32);
        H->v2 += H->v3;
        H->v3 = ROT(H->v3, 16);
        H->v3 ^= H->v2;
    }
}

HIDDEN int walk(S *s, int cur, unsigned char c) {
    int len = 0;
    do {
        unsigned char *m = (unsigned char *) s->w + cur;
        if (m[len] == c) {
            s->n = cur;
            len++;
            if (len == 5) break;
        }
        cur = (cur * 7 + 3) & 63;
    } while (cur > 9);
    return len;
}

int main(void) {
    static char w[80];
    for (int i = 0; i < 80; i++) w[i] = i * 13 % 7;
    S s = {1, 2, 3, 4, 5, w};
    straight(&s);
    rounds(&s, 9);
    int r = walk(&s, 60, 3);
    printf("%lx %lx %lx %lx %u %d\n", s.v0, s.v1, s.v2, s.v3, s.n, r);
}
