#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static bool parse(const char *text, uint64_t *result) {
    if (*text < '0' || *text > '9') return false;
#if defined(CHECK_DIGITS)
    uint64_t value = 0;
    for (; *text; ++text) {
        const unsigned digit = (unsigned char)*text - (unsigned)'0';
        if (digit > 9 || __builtin_mul_overflow(value, UINT64_C(10), &value) ||
            __builtin_add_overflow(value, (uint64_t)digit, &value)) return false;
    }
    *result = value;
#else
    char *end;
    errno = 0;
    const unsigned long long value = strtoull(text, &end, 10);
    if (*end || errno == ERANGE) return false;
#if ULLONG_MAX > UINT64_MAX
    if (value > UINT64_MAX) return false;
#endif
    *result = (uint64_t)value;
#endif
    return true;
}

static uint64_t nanoseconds(const struct timespec *time) {
    return (uint64_t)time->tv_sec * UINT64_C(1000000000) + (uint64_t)time->tv_nsec;
}

int main(int argc, char **argv) {
    uint64_t rounds, expected;
    if (argc < 4 || !parse(argv[1], &rounds) || !parse(argv[2], &expected)) return 2;
    uint64_t checksum = 0;
    struct timespec start, end;
    if (clock_gettime(CLOCK_MONOTONIC, &start)) return 4;
    for (uint64_t pass = 0; pass < rounds; ++pass) {
        for (int i = 3; i < argc; ++i) {
            uint64_t value;
            if (!parse(argv[i], &value)) return 3;
            checksum ^= value;
        }
    }
    if (clock_gettime(CLOCK_MONOTONIC, &end)) return 4;
    if (checksum != expected) return 5;
    printf("%" PRIu64 "\n", nanoseconds(&end) - nanoseconds(&start));
}
