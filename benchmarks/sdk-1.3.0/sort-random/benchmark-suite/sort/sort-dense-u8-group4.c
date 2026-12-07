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

static void put_in_order(uint64_t *left, uint64_t *right) {
    const uint64_t a = *left, b = *right;
    const int ordered = a <= b;
    *left = ordered ? a : b;
    *right = ordered ? b : a;
}

static void sort_small(uint64_t *values, size_t width) {
    if (width < 2) return;
    if (width > 4) {
        for (size_t index = 1; index < width; ++index) {
            const uint64_t item = values[index];
            size_t cursor = index;
            while (cursor > 0 && values[cursor - 1] > item) {
                values[cursor] = values[cursor - 1];
                --cursor;
            }
            values[cursor] = item;
        }
        return;
    }
    if (width == 2) {
        put_in_order(values, values + 1);
        return;
    }
    if (width == 3) {
        put_in_order(values, values + 1);
        put_in_order(values + 1, values + 2);
        put_in_order(values, values + 1);
        return;
    }
    put_in_order(values, values + 1);
    put_in_order(values + 2, values + 3);
    put_in_order(values, values + 2);
    put_in_order(values + 1, values + 3);
    put_in_order(values + 1, values + 2);
}

static void refine(uint64_t *values, uint64_t *scratch, uint32_t *buckets,
                   size_t length, unsigned shift) {
    memset(buckets, 0, 256 * sizeof(*buckets));
    for (size_t i = 0; i < length; i++)
        buckets[(values[i] >> shift) & 255]++;
    uint32_t next = 0;
    for (size_t b = 0; b < 256; b++) {
        const uint32_t amount = buckets[b];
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
            refine(values + start, scratch + start, buckets + 256, end - start, shift - 8);
        } else {
            sort_small(values + start, end - start);
        }
        start = end;
    }
}

static void write_counts(uint64_t *values, const uint8_t *counts,
                         size_t limit, uint64_t minimum) {
    size_t i = 0;
    size_t bucket = 0;
    if (limit >= 4 && count > 768) {
        for (; bucket <= limit - 4 && i < count - 768; bucket += 4) {
            const size_t width0 = counts[bucket + 0];
            const size_t width1 = counts[bucket + 1];
            const size_t width2 = counts[bucket + 2];
            const size_t width3 = counts[bucket + 3];
            const uint64_t item0 = minimum + bucket + 0;
            values[i + 0] = item0;
            values[i + 1] = item0;
            values[i + 2] = item0;
            values[i + 3] = item0;
            for (size_t duplicate = 4; duplicate < width0; duplicate++)
                values[i + duplicate] = item0;
            i += width0;
            const uint64_t item1 = minimum + bucket + 1;
            values[i + 0] = item1;
            values[i + 1] = item1;
            values[i + 2] = item1;
            values[i + 3] = item1;
            for (size_t duplicate = 4; duplicate < width1; duplicate++)
                values[i + duplicate] = item1;
            i += width1;
            const uint64_t item2 = minimum + bucket + 2;
            values[i + 0] = item2;
            values[i + 1] = item2;
            values[i + 2] = item2;
            values[i + 3] = item2;
            for (size_t duplicate = 4; duplicate < width2; duplicate++)
                values[i + duplicate] = item2;
            i += width2;
            const uint64_t item3 = minimum + bucket + 3;
            values[i + 0] = item3;
            values[i + 1] = item3;
            values[i + 2] = item3;
            values[i + 3] = item3;
            for (size_t duplicate = 4; duplicate < width3; duplicate++)
                values[i + duplicate] = item3;
            i += width3;
        }
    }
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
        for (uint8_t entries = counts[bucket]; entries; entries--)
            values[i++] = item;
    }
}

static void radix(uint64_t *values, uint64_t *scratch, uint32_t *buckets) {
    const uint64_t *cursor = values;
    const uint64_t *limit = values + (count > 16 ? count - 16 : 0);
    const uint64_t *last = values + count - 1;
    while (cursor < limit) {
        if ((cursor[0] > cursor[1]) |
            (cursor[1] > cursor[2]) |
            (cursor[2] > cursor[3]) |
            (cursor[3] > cursor[4]) |
            (cursor[4] > cursor[5]) |
            (cursor[5] > cursor[6]) |
            (cursor[6] > cursor[7]) |
            (cursor[7] > cursor[8]) |
            (cursor[8] > cursor[9]) |
            (cursor[9] > cursor[10]) |
            (cursor[10] > cursor[11]) |
            (cursor[11] > cursor[12]) |
            (cursor[12] > cursor[13]) |
            (cursor[13] > cursor[14]) |
            (cursor[14] > cursor[15]) |
            (cursor[15] > cursor[16]))
            break;
        cursor += 16;
    }
    while (cursor < last && cursor[0] <= cursor[1])
        cursor++;
    if (cursor == last)
        return;
    if (((values[0] ^ values[1]) >> 56) != 0) {
        refine(values, scratch, buckets, count, 56);
        return;
    }
    if (values[0] < count) {
        uint8_t *direct_counts = (uint8_t *)scratch;
        memset(direct_counts, 0, count * sizeof(*direct_counts));
        size_t counted = 0;
        for (; counted < count; counted++) {
            const uint64_t item = values[counted];
            if (item >= count || direct_counts[item] == UINT8_MAX) break;
            direct_counts[item]++;
        }
        if (counted == count) {
            write_counts(values, direct_counts, count, 0);
            return;
        }
    }
    uint64_t common = values[0], combined = common;
    for (size_t i = 1; i < count; i++) {
        const uint64_t item = values[i];
        common &= item;
        combined |= item;
    }
    if (combined < 262144) {
        uint64_t *source = values, *target = scratch;
        uint32_t *histogram = buckets;
        if (combined > 511) {
            memset(buckets, 0, 1024 * sizeof(*buckets));
            for (size_t j = 0; j < count; j++) {
                const uint64_t item = values[j];
                buckets[item & 511]++;
                buckets[512 + (item >> 9)]++;
            }
        } else {
            memset(buckets, 0, 512 * sizeof(*buckets));
            for (size_t j = 0; j < count; j++)
                buckets[values[j] & 511]++;
        }
        for (unsigned shift = 0; combined; combined >>= 9, shift += 9, histogram += 512) {
            uint32_t next = 0;
            for (size_t bucket = 0; bucket < 512; bucket++) {
                const uint32_t amount = histogram[bucket];
                histogram[bucket] = next;
                next += amount;
            }
            for (size_t j = 0; j < count; j++) {
                const uint64_t item = source[j];
                target[histogram[(item >> shift) & 511]++] = item;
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
    for (uint64_t upper = common ^ combined; upper > 255; upper >>= 8)
        shift += 8;
    refine(values, scratch, buckets, count, shift);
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
    uint32_t *buckets = calloc(8 * 256, sizeof(*buckets));
    if (!input || !expected || !values || !scratch || !buckets) abort();
    read_fixture(argv[1], "in", input);
    read_fixture(argv[1], "out", expected);
    for (unsigned round = 0; round < 13; round++) {
        memcpy(values, input, size);
        const int64_t start = nanoseconds();
        radix(values, scratch, buckets);
        const int64_t elapsed = nanoseconds() - start;
        if (memcmp(values, expected, size) != 0) abort();
        printf("%s %" PRId64 "\n", argv[1], elapsed);
    }
    free(buckets);
    free(scratch);
    free(values);
    free(expected);
    free(input);
    return 0;
}
