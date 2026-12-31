#include <stdio.h>

/* Products that count a shift, of a word in memory and another one, in a function with more values
   than registers. The address, the other factor and the product then compete for the same ones. */
unsigned long factors[4] = {3, 5, 7, 11};
unsigned long sums[16];

__attribute__((noinline)) unsigned long mix(unsigned long *places, unsigned long *factor,
                                            unsigned long by, unsigned long one) {
    unsigned long a = places[0], b = places[1], c = places[2], d = places[3];
    unsigned long e = places[4], f = places[5], g = places[6], h = places[7];
    unsigned long i = places[8], j = places[9], k = places[10], l = places[11];
    for (int round = 0; round < 40; round++) {
        a += b ^ c;
        b += c ^ d;
        c += d ^ e;
        d += e ^ f;
        e += f ^ g;
        f += g ^ h;
        g += h ^ i;
        h += i ^ j;
        i += j ^ k;
        j += k ^ l;
        k += l ^ a;
        l += a ^ b;
    }
    one ^= one << ((factor[one & 3] * by) & 63);
    one ^= i << ((by * *factor) & 63);
    one ^= c >> ((*factor * by) & 63);
    factor[0] += by;
    return one + a + b + c + d + e + f + g + h + i + j + k + l + by;
}

int main(void) {
    unsigned long total = 1;
    for (int round = 0; round < 5; round++) {
        for (int i = 0; i < 16; i++) sums[i] = i * 77 + round;
        total = total * 31 + mix(sums, &factors[round & 1], round + 2, 9 + round);
        printf("%lx\n", total);
    }
    return 0;
}
