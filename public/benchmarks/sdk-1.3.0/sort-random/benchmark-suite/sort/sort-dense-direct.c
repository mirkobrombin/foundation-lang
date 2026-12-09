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

static void write_counts(uint64_t *values, const uint32_t *counts,
                         size_t limit, uint64_t minimum) {
    size_t i = 0;
    size_t bucket = 0;
    for (; bucket < limit && i < count - 3; bucket++) {
        const size_t width = counts[bucket];
        const uint64_t item = minimum + bucket;
        values[i + 0] = item;
        values[i + 1] = item;
        values[i + 2] = item;
        values[i + 3] = item;
        for (size_t duplicate = 4; duplicate < width; duplicate++)
            values[i + duplicate] = item;
        i += width;
    }
    for (; bucket < limit && i < count; bucket++) {
        const uint64_t item = minimum + bucket;
        for (uint32_t entries = counts[bucket]; entries; entries--)
            values[i++] = item;
    }
}

static void radix(uint64_t *values, uint64_t *scratch) {
    const uint64_t *cursor = values;
    const uint64_t *limit = values + (count > 8 ? count - 8 : 0);
    const uint64_t *last = values + count - 1;
    while (cursor < limit) {
        if ((cursor[0] > cursor[1]) |
            (cursor[1] > cursor[2]) |
            (cursor[2] > cursor[3]) |
            (cursor[3] > cursor[4]) |
            (cursor[4] > cursor[5]) |
            (cursor[5] > cursor[6]) |
            (cursor[6] > cursor[7]) |
            (cursor[7] > cursor[8]))
            break;
        cursor += 8;
    }
    while (cursor < last && cursor[0] <= cursor[1])
        cursor++;
    if (cursor == last)
        return;
    uint32_t *direct_counts = (uint32_t *)scratch;
    memset(direct_counts, 0, count * sizeof(*direct_counts));
    size_t counted = 0;
    for (; counted < count; counted++) {
        const uint64_t item = values[counted];
        if (item >= count) break;
        direct_counts[item]++;
    }
    if (counted == count) {
        write_counts(values, direct_counts, count, 0);
        return;
    }
    size_t i = 1;

    uint64_t minimum = values[0], maximum = minimum;
    for (i = 1; i < count; i++) {
        const uint64_t item = values[i];
        if (item < minimum) minimum = item;
        if (item > maximum) maximum = item;
    }
    const uint64_t range = maximum - minimum;
    if (range < count) {
        uint32_t *counts = (uint32_t *)scratch;
        const size_t limit = (size_t)range + 1;
        memset(counts, 0, limit * sizeof(*counts));
        for (i = 0; i < count; i++)
            counts[values[i] - minimum]++;
        write_counts(values, counts, limit, minimum);
        return;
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
