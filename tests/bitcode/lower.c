#include <stdio.h>

// Only the lower half of a long word counts, as a number with a sign.
struct pair {
    unsigned long word;
    long other;
};

__attribute__((noinline)) static long lower(struct pair *pairs, long at) {
    return (int)pairs[at].word;
}

__attribute__((noinline)) static long pick(const long *values, const unsigned long *word) {
    return values[(int)*word];
}

__attribute__((noinline)) static long sum(const unsigned long *words, long count) {
    long total = 0;
    for (long i = 0; i < count; i++) total += (long)(int)words[i] * 3;
    return total;
}

int main(void) {
    struct pair pairs[2] = {{0x12345678fffffffeul, 1}, {0xffffffff00000005ul, 2}};
    const long values[4] = {10, 20, 30, 40};
    const unsigned long word = 0x7700000002ul;
    const unsigned long words[3] = {0x1ffffffffull, 0x2000000007ul, 0xabcdef0080000000ul};
    printf("%ld %ld\n", lower(pairs, 0), lower(pairs, 1));
    printf("%ld %ld\n", pick(values, &word), sum(words, 3));
    return 0;
}
