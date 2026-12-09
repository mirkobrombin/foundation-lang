#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t reverse_digits(uint64_t digits) {
    const uint64_t nibbles = ((digits & UINT64_C(0x0F0F0F0F0F0F0F0F)) << 4) | ((digits >> 4) & UINT64_C(0x0F0F0F0F0F0F0F0F));
    const uint64_t bytes = ((nibbles & UINT64_C(0x00FF00FF00FF00FF)) << 8) | ((nibbles >> 8) & UINT64_C(0x00FF00FF00FF00FF));
    const uint64_t words = ((bytes & UINT64_C(0x0000FFFF0000FFFF)) << 16) | ((bytes >> 16) & UINT64_C(0x0000FFFF0000FFFF));
    return (words << 32) | (words >> 32);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const unsigned long size = strtoul(argv[1], NULL, 10);
    if (size < 2 || size > 12) return 2;
    uint64_t order = UINT64_C(0xBA9876543210);
    uint8_t rotations[12] = {0};
    unsigned rank = (unsigned)size;
    int64_t maximum = 0, checksum = 0, sign = 1;
    for (;;) {
        while (rank > 1) {
            rotations[rank - 1] = (uint8_t)rank;
            --rank;
        }
        int64_t flips = 0;
        const uint64_t first = order & 15;
        if (first != 0) {
            if (((order >> (first << 2)) & 15) == 0) {
                flips = 1;
            } else {
                uint64_t work = order, head = first;
                while (head != 0) {
                    const uint64_t bits = (head + 1) << 2;
                    const uint64_t mask = (UINT64_C(1) << (bits & 63)) - 1;
                    const uint64_t reversed = reverse_digits(work & mask) >> ((64 - bits) & 63);
                    work = (work & ~mask) | reversed;
                    head = work & 15;
                    ++flips;
                }
            }
        }
        if (flips > maximum) maximum = flips;
        checksum += sign * flips;
        sign = -sign;
        while (rank < size) {
            const unsigned shift = (rank << 2) & 63;
            const unsigned bits = (shift + 4) & 63;
            const uint64_t mask = (UINT64_C(1) << bits) - 1;
            const uint64_t rotated = ((order & mask) >> 4) | ((order & 15) << shift);
            order = (order & ~mask) | rotated;
            if (--rotations[rank] != 0) break;
            ++rank;
        }
        if (rank == size) break;
    }
    printf("%" PRId64 "\nPfannkuchen(%lu) = %" PRId64 "\n", checksum, size, maximum);
}
