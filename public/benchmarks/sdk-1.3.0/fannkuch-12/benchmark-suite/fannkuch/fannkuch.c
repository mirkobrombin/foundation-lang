#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const uint64_t n = strtoull(argv[1], NULL, 10);
    if (n < 2 || n > 12) return 2;

    uint64_t order[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    uint64_t rotations[12] = {0};
    uint64_t rank = n;
    int64_t maximum = 0;
    int64_t checksum = 0;
    int64_t sign = 1;
    for (;;) {
        while (rank > 1) {
            rotations[rank - 1] = rank;
            --rank;
        }
        uint64_t work[12];
        memcpy(work, order, sizeof(work));
        int64_t flips = 0;
        while (work[0] != 0) {
            for (uint64_t left = 0, right = work[0]; left < right; ++left, --right) {
                const uint64_t value = work[left];
                work[left] = work[right];
                work[right] = value;
            }
            ++flips;
        }
        if (flips > maximum) maximum = flips;
        checksum += sign * flips;
        sign = -sign;

        while (rank < n) {
            const uint64_t first = order[0];
            for (uint64_t index = 0; index < rank; ++index) {
                order[index] = order[index + 1];
            }
            order[rank] = first;
            if (--rotations[rank] != 0) break;
            ++rank;
        }
        if (rank == n) break;
    }
    printf("%lld\nPfannkuchen(%llu) = %lld\n", (long long)checksum,
           (unsigned long long)n, (long long)maximum);
}
