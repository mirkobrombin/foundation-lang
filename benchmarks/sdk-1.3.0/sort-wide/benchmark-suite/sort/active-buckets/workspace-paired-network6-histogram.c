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
    if (width == 5) {
        const uint64_t lane0 = values[0];
        const uint64_t lane1 = values[1];
        const uint64_t lane2 = values[2];
        const uint64_t lane3 = values[3];
        const uint64_t lane4 = values[4];
        const bool ordered0 = lane0 <= lane1;
        const uint64_t lo0 = ordered0 ? lane0 : lane1;
        const uint64_t hi0 = ordered0 ? lane1 : lane0;
        const bool ordered1 = lane3 <= lane4;
        const uint64_t lo1 = ordered1 ? lane3 : lane4;
        const uint64_t hi1 = ordered1 ? lane4 : lane3;
        const bool ordered2 = lane2 <= hi1;
        const uint64_t lo2 = ordered2 ? lane2 : hi1;
        const uint64_t hi2 = ordered2 ? hi1 : lane2;
        const bool ordered3 = lo2 <= lo1;
        const uint64_t lo3 = ordered3 ? lo2 : lo1;
        const uint64_t hi3 = ordered3 ? lo1 : lo2;
        const bool ordered4 = hi0 <= hi2;
        const uint64_t lo4 = ordered4 ? hi0 : hi2;
        const uint64_t hi4 = ordered4 ? hi2 : hi0;
        const bool ordered5 = lo0 <= hi3;
        const uint64_t lo5 = ordered5 ? lo0 : hi3;
        const uint64_t hi5 = ordered5 ? hi3 : lo0;
        const bool ordered6 = lo5 <= lo3;
        const uint64_t lo6 = ordered6 ? lo5 : lo3;
        const uint64_t hi6 = ordered6 ? lo3 : lo5;
        const bool ordered7 = lo4 <= hi5;
        const uint64_t lo7 = ordered7 ? lo4 : hi5;
        const uint64_t hi7 = ordered7 ? hi5 : lo4;
        const bool ordered8 = lo7 <= hi6;
        const uint64_t lo8 = ordered8 ? lo7 : hi6;
        const uint64_t hi8 = ordered8 ? hi6 : lo7;
        values[0] = lo6;
        values[1] = lo8;
        values[2] = hi8;
        values[3] = hi7;
        values[4] = hi4;
        return;
    }
    if (width == 6) {
        const uint64_t lane0 = values[0];
        const uint64_t lane1 = values[1];
        const uint64_t lane2 = values[2];
        const uint64_t lane3 = values[3];
        const uint64_t lane4 = values[4];
        const uint64_t lane5 = values[5];
        const bool ordered0 = lane0 <= lane5;
        const uint64_t lo0 = ordered0 ? lane0 : lane5;
        const uint64_t hi0 = ordered0 ? lane5 : lane0;
        const bool ordered1 = lane1 <= lane3;
        const uint64_t lo1 = ordered1 ? lane1 : lane3;
        const uint64_t hi1 = ordered1 ? lane3 : lane1;
        const bool ordered2 = lane2 <= lane4;
        const uint64_t lo2 = ordered2 ? lane2 : lane4;
        const uint64_t hi2 = ordered2 ? lane4 : lane2;
        const bool ordered3 = lo1 <= lo2;
        const uint64_t lo3 = ordered3 ? lo1 : lo2;
        const uint64_t hi3 = ordered3 ? lo2 : lo1;
        const bool ordered4 = hi1 <= hi2;
        const uint64_t lo4 = ordered4 ? hi1 : hi2;
        const uint64_t hi4 = ordered4 ? hi2 : hi1;
        const bool ordered5 = lo0 <= lo4;
        const uint64_t lo5 = ordered5 ? lo0 : lo4;
        const uint64_t hi5 = ordered5 ? lo4 : lo0;
        const bool ordered6 = hi3 <= hi0;
        const uint64_t lo6 = ordered6 ? hi3 : hi0;
        const uint64_t hi6 = ordered6 ? hi0 : hi3;
        const bool ordered7 = lo5 <= lo3;
        const uint64_t lo7 = ordered7 ? lo5 : lo3;
        const uint64_t hi7 = ordered7 ? lo3 : lo5;
        const bool ordered8 = lo6 <= hi5;
        const uint64_t lo8 = ordered8 ? lo6 : hi5;
        const uint64_t hi8 = ordered8 ? hi5 : lo6;
        const bool ordered9 = hi4 <= hi6;
        const uint64_t lo9 = ordered9 ? hi4 : hi6;
        const uint64_t hi9 = ordered9 ? hi6 : hi4;
        const bool ordered10 = hi7 <= lo8;
        const uint64_t lo10 = ordered10 ? hi7 : lo8;
        const uint64_t hi10 = ordered10 ? lo8 : hi7;
        const bool ordered11 = hi8 <= lo9;
        const uint64_t lo11 = ordered11 ? hi8 : lo9;
        const uint64_t hi11 = ordered11 ? lo9 : hi8;
        values[0] = lo7;
        values[1] = lo10;
        values[2] = hi10;
        values[3] = lo11;
        values[4] = hi11;
        values[5] = hi9;
        return;
    }
    if (width > 6) {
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
        const uint64_t lane0 = values[0];
        const uint64_t lane1 = values[1];
        const uint64_t lane2 = values[2];
        const int inOrder0 = lane0 <= lane1;
        const uint64_t low0 = inOrder0 ? lane0 : lane1;
        const uint64_t high0 = inOrder0 ? lane1 : lane0;
        const int inOrder1 = high0 <= lane2;
        const uint64_t low1 = inOrder1 ? high0 : lane2;
        const uint64_t high1 = inOrder1 ? lane2 : high0;
        const int inOrder2 = low0 <= low1;
        const uint64_t low2 = inOrder2 ? low0 : low1;
        const uint64_t high2 = inOrder2 ? low1 : low0;
        values[0] = low2;
        values[1] = high2;
        values[2] = high1;
        return;
    }
    const uint64_t lane0 = values[0];
    const uint64_t lane1 = values[1];
    const uint64_t lane2 = values[2];
    const uint64_t lane3 = values[3];
    const int inOrder0 = lane0 <= lane1;
    const uint64_t low0 = inOrder0 ? lane0 : lane1;
    const uint64_t high0 = inOrder0 ? lane1 : lane0;
    const int inOrder1 = lane2 <= lane3;
    const uint64_t low1 = inOrder1 ? lane2 : lane3;
    const uint64_t high1 = inOrder1 ? lane3 : lane2;
    const int inOrder2 = low0 <= low1;
    const uint64_t low2 = inOrder2 ? low0 : low1;
    const uint64_t high2 = inOrder2 ? low1 : low0;
    const int inOrder3 = high0 <= high1;
    const uint64_t low3 = inOrder3 ? high0 : high1;
    const uint64_t high3 = inOrder3 ? high1 : high0;
    const int inOrder4 = low3 <= high2;
    const uint64_t low4 = inOrder4 ? low3 : high2;
    const uint64_t high4 = inOrder4 ? high2 : low3;
    values[0] = low2;
    values[1] = low4;
    values[2] = high4;
    values[3] = high3;
}

static void refine(uint64_t *values, uint64_t *scratch, uint32_t *buckets, uint64_t *children,
                   size_t length, unsigned shift) {
    const uint16_t marker = 1;
    const unsigned position = shift >> 3;
    const unsigned byte = *(const unsigned char *)&marker == 1 ? position : 7 - position;
    memset(buckets, 0, 256 * sizeof(*buckets));
    size_t histogram_index = 0;
    for (; histogram_index + 1 < length; histogram_index += 2) {
        const unsigned left = ((const unsigned char *)&values[histogram_index])[byte];
        const unsigned right = ((const unsigned char *)&values[histogram_index + 1])[byte];
        const uint32_t count_left = buckets[left];
        const uint32_t count_right = buckets[right];
        buckets[left] = count_left + 1;
        buckets[right] = count_right + 1 + (left == right);
    }
    for (; histogram_index < length; histogram_index++)
        buckets[((const unsigned char *)&values[histogram_index])[byte]]++;
    size_t child_count = 0;
    uint32_t next = 0;
    for (size_t b = 0; b < 256; b++) {
        const uint32_t amount = buckets[b];
        buckets[b] = next;
        children[child_count] = next | ((uint64_t)amount << 32);
        child_count += amount > 1;
        next += amount;
    }
    size_t i = 0;
    for (; i + 1 < length; i += 2) {
        const uint64_t left = values[i], right = values[i + 1];
        const unsigned digit_left = ((const unsigned char *)&values[i])[byte];
        const unsigned digit_right = ((const unsigned char *)&values[i + 1])[byte];
        const uint32_t dest_left = buckets[digit_left];
        const uint32_t dest_right = buckets[digit_right] + (digit_left == digit_right);
        scratch[dest_left] = left;
        scratch[dest_right] = right;
        buckets[digit_left] = dest_left + 1;
        buckets[digit_right] = dest_right + 1;
    }
    for (; i < length; i++) {
        const uint64_t item = values[i];
        scratch[buckets[((const unsigned char *)&values[i])[byte]]++] = item;
    }
    memcpy(values, scratch, length * sizeof(*values));
    if (shift == 0) return;

    for (size_t child = 0; child < child_count; child++) {
        const uint64_t span = children[child];
        const size_t begin = (uint32_t)span;
        const size_t width = span >> 32;
        if (width > 32) {
            refine(values + begin, scratch + begin, buckets + 256, children + 256, width, shift - 8);
        } else {
            sort_small(values + begin, width);
        }
    }
}

static void write_counts(uint64_t *values, const uint8_t *counts,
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
        for (uint8_t entries = counts[bucket]; entries; entries--)
            values[i++] = item;
    }
}

static int is_ordered(const uint64_t *values) {
    const uint64_t *cursor = values;
    const uint64_t *limit = values + (count > 16 ? count - 16 : 0);
    const uint64_t *last = values + count - 1;
    if (values[0] > values[1] || values[0] > *last) return 0;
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
            return 0;
        cursor += 16;
    }
    while (cursor < last && cursor[0] <= cursor[1])
        cursor++;
    return cursor == last;
}

static void radix(uint64_t *values, uint64_t *scratch, uint32_t *buckets) {
    uint64_t *children = (uint64_t *)(buckets + 8 * 256);
    if (is_ordered(values))
        return;
    if (((values[0] ^ values[1]) >> 56) != 0) {
        refine(values, scratch, buckets, children, count, 56);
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
    refine(values, scratch, buckets, children, count, shift);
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
    uint32_t *buckets = calloc(8 * 256, sizeof(*buckets) + sizeof(uint64_t));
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
