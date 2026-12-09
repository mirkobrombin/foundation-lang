#define _POSIX_C_SOURCE 200809L
#include <openssl/crypto.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t nanoseconds(void) {
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        abort();
    }
    return (uint64_t)value.tv_sec * 1000000000 + (uint64_t)value.tv_nsec;
}

static unsigned char *copy(const unsigned char *input, size_t length) {
    unsigned char *result = malloc(length);
    if (result == NULL) {
        abort();
    }
    memcpy(result, input, length);
    return result;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        return 2;
    }
    char path[64];
    if (snprintf(path, sizeof(path), "fixtures/%s.bin", argv[1]) >= (int)sizeof(path)) {
        return 3;
    }
    FILE *fixture = fopen(path, "rb");
    if (fixture == NULL) {
        return 4;
    }
    unsigned char input[4096];
    const size_t length = fread(input, 1, sizeof(input), fixture);
    if (ferror(fixture) || length == 0) {
        fclose(fixture);
        return 5;
    }
    fclose(fixture);
    const long rounds = strtol(argv[2], NULL, 10);
    unsigned char *result = copy(input, length);
    if (memcmp(result, input, length) != 0) {
        return 6;
    }
    const uint64_t start = nanoseconds();
    for (long round = 0; round < rounds; ++round) {
        unsigned char *previous = result;
        result = copy(input, length);
        OPENSSL_cleanse(previous, length);
        free(previous);
    }
    const uint64_t elapsed = nanoseconds() - start;
    if (memcmp(result, input, length) != 0) {
        return 7;
    }
    OPENSSL_cleanse(result, length);
    free(result);
    printf("%llu\n", (unsigned long long)elapsed);
    return 0;
}
