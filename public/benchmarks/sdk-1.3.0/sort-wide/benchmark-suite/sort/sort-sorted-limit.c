#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { count = 100000 };

static void read_fixture(const char *profile, const char *suffix, uint64_t *values) {
    char path[80];
    if (snprintf(path, sizeof(path), "fixtures/%s.%s", profile, suffix) >= (int)sizeof(path))
        abort();
    FILE *file = fopen(path, "rb");
    if (!file || fread(values, sizeof(*values), count, file) != count || fclose(file))
        abort();
}

static void refine(uint64_t *values, uint64_t *scratch, size_t length, unsigned shift) {
    size_t buckets[256] = {0};
    for (size_t i = 0; i < length; i++)
        buckets[(values[i] >> shift) & 255]++;
    size_t next = 0;
    for (size_t b = 0; b < 256; b++) {
        const size_t amount = buckets[b];
        buckets[b] = next;
        next += amount;
    }
    for (size_t i = 0; i < length; i++) {
        const uint64_t item = values[i];
        scratch[buckets[(item >> shift) & 255]++] = item;
    }
    memcpy(values, scratch, length * sizeof(*values));
    if (shift == 0) return;

    size_t start = 0;
    for (size_t b = 0; b < 256; b++) {
        const size_t end = buckets[b];
        if (end - start > 32) {
            refine(values + start, scratch + start, end - start, shift - 8);
        } else {
            for (size_t current = start + 1; current < end; current++) {
                const uint64_t item = values[current];
                size_t cursor = current;
                while (cursor > start && values[cursor - 1] > item) {
                    values[cursor] = values[cursor - 1];
                    cursor--;
                }
                values[cursor] = item;
            }
        }
        start = end;
    }
}

static void radix(uint64_t *values, uint64_t *scratch) {
    size_t i = 1;
    const size_t limit = count >= 8 ? count - 7 : 0;
    while (i < limit) {
        const int inversions =
            (values[i + 0 - 1] > values[i + 0]) |
            (values[i + 1 - 1] > values[i + 1]) |
            (values[i + 2 - 1] > values[i + 2]) |
            (values[i + 3 - 1] > values[i + 3]) |
            (values[i + 4 - 1] > values[i + 4]) |
            (values[i + 5 - 1] > values[i + 5]) |
            (values[i + 6 - 1] > values[i + 6]) |
            (values[i + 7 - 1] > values[i + 7]);
        if (inversions != 0) break;
        i += 8;
    }
    while (i < count && values[i - 1] <= values[i])
        i++;
    if (i == count) return;

    uint64_t minimum = values[0], maximum = minimum;
    for (i = 1; i < count; i++) {
        const uint64_t item = values[i];
        if (item < minimum) minimum = item;
        if (item > maximum) maximum = item;
    }
    if (maximum < 262144) {
        uint64_t *source = values, *target = scratch;
        for (unsigned shift = 0; maximum; maximum >>= 9, shift += 9) {
            size_t buckets[512] = {0};
            for (size_t j = 0; j < count; j++)
                buckets[(source[j] >> shift) & 511]++;
            size_t next = 0;
            for (size_t bucket = 0; bucket < 512; bucket++) {
                const size_t amount = buckets[bucket];
                buckets[bucket] = next;
                next += amount;
            }
            for (size_t j = 0; j < count; j++) {
                const uint64_t item = source[j];
                target[buckets[(item >> shift) & 511]++] = item;
            }
            uint64_t *previous = source;
            source = target;
            target = previous;
        }
        if (source != values)
            memcpy(values, source, count * sizeof(*values));
        return;
    }
    unsigned shift = 0;
    for (uint64_t upper = minimum ^ maximum; upper > 255; upper >>= 8)
        shift += 8;
    refine(values, scratch, count, shift);
}

static int64_t nanoseconds(void) {
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) abort();
    return (int64_t)value.tv_sec * INT64_C(1000000000) + value.tv_nsec;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const size_t size = count * sizeof(uint64_t);
    uint64_t *input = malloc(size), *expected = malloc(size);
    uint64_t *values = malloc(size), *scratch = malloc(size);
    if (!input || !expected || !values || !scratch) abort();
    read_fixture(argv[1], "in", input);
    read_fixture(argv[1], "out", expected);
    for (unsigned round = 0; round < 13; round++) {
        memcpy(values, input, size);
        const int64_t start = nanoseconds();
        radix(values, scratch);
        const int64_t elapsed = nanoseconds() - start;
        if (memcmp(values, expected, size) != 0) abort();
        printf("%s %" PRId64 "\n", argv[1], elapsed);
    }
    free(scratch);
    free(values);
    free(expected);
    free(input);
    return 0;
}
