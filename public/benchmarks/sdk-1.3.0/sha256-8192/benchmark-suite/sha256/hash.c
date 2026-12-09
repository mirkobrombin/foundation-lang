#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <openssl/sha.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void load(const char *profile, const char *suffix, unsigned char *output, size_t size) {
    char path[80];
    if (snprintf(path, sizeof(path), "fixtures/%s.%s", profile, suffix) >= (int)sizeof(path))
        abort();
    FILE *file = fopen(path, "rb");
    if (!file || fread(output, 1, size, file) != size || fclose(file))
        abort();
}

static int64_t nanoseconds(void) {
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) abort();
    return (int64_t)value.tv_sec * INT64_C(1000000000) + value.tv_nsec;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const size_t size = strtoul(argv[1], NULL, 10);
    const unsigned long rounds = strtoul(argv[2], NULL, 10);
    unsigned char *input = malloc(size);
    unsigned char expected[SHA256_DIGEST_LENGTH], digest[SHA256_DIGEST_LENGTH];
    if (!input) abort();
    load(argv[1], "bin", input, size);
    load(argv[1], "sha", expected, sizeof(expected));
    if (!SHA256(input, size, digest)) abort();
    const int64_t start = nanoseconds();
    for (unsigned long i = 0; i < rounds; i++) {
        if (!SHA256(input, size, digest)) abort();
    }
    const int64_t elapsed = nanoseconds() - start;
    if (memcmp(digest, expected, sizeof(digest))) abort();
    free(input);
    printf("%" PRId64 "\n", elapsed);
    return 0;
}
