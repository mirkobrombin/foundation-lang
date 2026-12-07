#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

static uint64_t convert(uint64_t timestamp, uint64_t origin, uint64_t basis) {
    return basis + ((timestamp - origin) * UINT64_C(48000)) / UINT64_C(1000000000);
}

int main(void) {
    uint64_t checksum = 0;
    uint64_t timestamp = UINT64_C(1000000000000);
    for (uint64_t index = 0; index < UINT64_C(120000000); ++index) {
        checksum ^= convert(timestamp, UINT64_C(999999000000), 7);
        timestamp += 20833 + (index & 7);
    }
    printf("timestamps %" PRIu64 "\n", checksum);
    return 0;
}
