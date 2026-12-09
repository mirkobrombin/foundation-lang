#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char chunk[65536];
static size_t used;

static void flush(void) {
    if (fwrite(chunk, 1, used, stdout) != used) exit(3);
    used = 0;
}

static unsigned char *reserve_line(size_t length) {
    if (used > sizeof(chunk) - length) flush();
    unsigned char *line = chunk + used;
    used += length;
    return line;
}

static void header(const char *text) {
    flush();
    if (fputs(text, stdout) == EOF) exit(3);
}

static void copy_sequence(uint64_t length, const char *template) {
    const size_t template_length = strlen(template);
    size_t index = 0;
    const uint64_t period_bases = template_length * 60;
    if (length >= period_bases) {
        const size_t period_bytes = template_length * 61;
        unsigned char *period = malloc(period_bytes);
        if (period == NULL) abort();
        for (size_t row = 0; row < template_length; ++row) {
            unsigned char *line = period + row * 61;
            for (size_t column = 0; column < 60; ++column) {
                line[column] = (unsigned char)template[index++];
                if (index == template_length) index = 0;
            }
            line[60] = '\n';
        }
        while (length >= period_bases) {
            memcpy(reserve_line(period_bytes), period, period_bytes);
            length -= period_bases;
        }
        free(period);
    }
    while (length != 0) {
        const size_t width = length < 60 ? (size_t)length : 60;
        unsigned char *line = reserve_line(width + 1);
        for (size_t column = 0; column < width; ++column) {
            line[column] = (unsigned char)template[index++];
            if (index == template_length) index = 0;
        }
        line[width] = '\n';
        length -= width;
    }
}

static void weighted(uint64_t length, const char symbols[static 15], const double weights[static 15], uint32_t *seed) {
    const size_t count = 15;
    double cumulative[15];
    double total = 0.0;
    for (size_t index = 0; index < count; ++index) {
        total += weights[index];
        cumulative[index] = total;
    }
    uint32_t local_seed = *seed;
    while (length != 0) {
        const size_t width = length < 60 ? (size_t)length : 60;
        unsigned char *line = reserve_line(width + 1);
        for (size_t column = 0; column < width; ++column) {
            local_seed = (local_seed * 3877 + 29573) % 139968;
            const double sample = (double)local_seed / 139968.0;
            size_t selected = 4;
            if (sample >= cumulative[3]) {
                selected = (sample < cumulative[9]
                    ? (sample < cumulative[6]
                        ? (sample < cumulative[5]
                            ? (sample < cumulative[4]
                                ? 4
                                : 5)
                            : 6)
                        : (sample < cumulative[8]
                            ? (sample < cumulative[7]
                                ? 7
                                : 8)
                            : 9))
                    : (sample < cumulative[12]
                        ? (sample < cumulative[11]
                            ? (sample < cumulative[10]
                                ? 10
                                : 11)
                            : 12)
                        : (sample < cumulative[13]
                            ? 13
                            : 14)));
            } else {
                selected = (size_t)(sample >= cumulative[0]) +
                           (size_t)(sample >= cumulative[1]) +
                           (size_t)(sample >= cumulative[2]);
            }
            line[column] = (unsigned char)symbols[selected];
        }
        line[width] = '\n';
        length -= width;
    }
    *seed = local_seed;
}

static void weighted_four(uint64_t length, const char symbols[static 4], const double weights[static 4], uint32_t *seed) {
    const size_t count = 4;
    double cumulative[15];
    double total = 0.0;
    for (size_t index = 0; index < count; ++index) {
        total += weights[index];
        cumulative[index] = total;
    }
    uint32_t local_seed = *seed;
    while (length != 0) {
        const size_t width = length < 60 ? (size_t)length : 60;
        unsigned char *line = reserve_line(width + 1);
        for (size_t column = 0; column < width; ++column) {
            local_seed = (local_seed * 3877 + 29573) % 139968;
            const double sample = (double)local_seed / 139968.0;
            size_t selected = 0;
            selected = (size_t)(sample >= cumulative[0]) +
                       (size_t)(sample >= cumulative[1]) +
                       (size_t)(sample >= cumulative[2]);
            line[column] = (unsigned char)symbols[selected];
        }
        line[width] = '\n';
        length -= width;
    }
    *seed = local_seed;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char *end;
    const uint64_t n = strtoull(argv[1], &end, 10);
    if (*end != '\0' || end == argv[1] || n > 25000000) return 2;
    if (setvbuf(stdout, NULL, _IONBF, 0) != 0) return 3;
    uint32_t seed = 42;
    const double iub[] = {0.27, 0.12, 0.12, 0.27, 0.02, 0.02, 0.02, 0.02,
                          0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02};
    const double bases[] = {0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008};
    header(">ONE Homo sapiens alu\n");
    copy_sequence(n * 2, "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATC"
        "ACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAA"
        "ATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAG"
        "GCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCA"
        "CTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA");
    header(">TWO IUB ambiguity codes\n");
    weighted(n * 3, "acgtBDHKMNRSVWY", iub, &seed);
    header(">THREE Homo sapiens frequency\n");
    weighted_four(n * 5, "acgt", bases, &seed);
    flush();
    return 0;
}
