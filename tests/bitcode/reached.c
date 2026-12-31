/* Storage that a loop reads by its place in the frame while a pointer made before the loop leads
   into it, in functions with much more code around the loop than inside. */
#include <stdio.h>

static long masks[8] = {13, 11, 7, 5, 3, 2, 1, 0};

#define SAY(n) if (mode == n) { printf("way %d %ld\n", n, count * n); count ^= n; }
#define SOME(n) SAY(n) SAY(n + 1) SAY(n + 2) SAY(n + 3) SAY(n + 4) SAY(n + 5) SAY(n + 6) SAY(n + 7)

/* The pointer is one of two places of the list, and the loop writes there between two reads. */
__attribute__((noinline)) static long chosen(int mode, int second, long count) {
    long list[4] = {1000, 2000, 3000, 4000};
    SOME(1)
    SOME(9)
    long *place = &list[second ? 2 : 0];
    long kept = *place;
    for (int i = 0; i < 6; i++) {
        kept += masks[(count + i) & 7];
        *place = kept;
        count += list[0] | 1;
        kept ^= masks[(count ^ i) & 7];
        *place = kept;
        count += list[0] >> 1;
    }
    SOME(20)
    SOME(28)
    return count + list[0] + list[2];
}

/* Every round reads the same place, which the pointer changes in some of them. */
__attribute__((noinline)) static long steady(int mode, int second, long count) {
    long list[4] = {1000, 2000, 3000, 4000};
    SOME(1)
    SOME(9)
    long *place = &list[second ? 2 : 0];
    for (int i = 0; i < 6; i++) {
        count += list[0];
        *place += masks[i & 7];
    }
    SOME(20)
    SOME(28)
    return count + list[0] + list[2];
}

__attribute__((noinline)) static void bump(long *place, long by) { *place += by; }

/* A call gets the pointer in every round. */
__attribute__((noinline)) static long lent(int mode, int second, long count) {
    long list[4] = {1000, 2000, 3000, 4000};
    SOME(1)
    SOME(9)
    long *place = &list[second ? 2 : 0];
    for (int i = 0; i < 6; i++) {
        count += list[0];
        bump(place, masks[i & 7] + count);
        count ^= list[0];
        bump(place, i);
        count += list[0] >> 2;
    }
    SOME(20)
    SOME(28)
    return count + list[0] + list[2];
}

/* The whole list is lent, and the rounds read its first number. */
__attribute__((noinline)) static long whole(int mode, long count) {
    long list[4] = {1000, 2000, 3000, 4000};
    SOME(1)
    SOME(9)
    long *place = list;
    for (int i = 0; i < 6; i++) {
        count += list[0];
        bump(place, masks[i & 7] + count);
        count ^= list[0];
        bump(place, i);
        count += list[0] >> 2;
    }
    SOME(20)
    SOME(28)
    return count + list[0] + list[2];
}

int main(void) {
    for (int mode = 0; mode < 40; mode += 13) {
        printf("%ld %ld\n", chosen(mode, 0, mode), chosen(mode, 1, mode + 5));
        printf("%ld %ld\n", steady(mode, 0, mode), steady(mode, 1, mode + 5));
        printf("%ld %ld\n", lent(mode, 0, mode), lent(mode, 1, mode + 5));
        printf("%ld\n", whole(mode, mode + 2));
    }
    return 0;
}
