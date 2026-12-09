#define _POSIX_C_SOURCE 200809L
#include <openssl/evp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int load(const char *profile, const char *suffix, unsigned char *data, size_t capacity) {
    char path[64];
    if (snprintf(path, sizeof(path), "fixtures/%s.%s", profile, suffix) >= (int)sizeof(path)) {
        return -1;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return -1;
    }
    const size_t count = fread(data, 1, capacity, file);
    const int status = ferror(file);
    fclose(file);
    return status ? -1 : (int)count;
}

static uint64_t nanoseconds(void) {
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        abort();
    }
    return (uint64_t)value.tv_sec * 1000000000 + (uint64_t)value.tv_nsec;
}

struct codec {
    const unsigned char *input;
    const unsigned char *expected;
    int input_length;
    int expected_length;
    int output_capacity;
    int padding;
    int (*apply)(unsigned char *, const unsigned char *, int);
};

static unsigned char *encode_or_decode(const struct codec *codec) {
    unsigned char *output = malloc((size_t)codec->output_capacity);
    if (output == NULL) {
        abort();
    }
    const int length = codec->apply(output, codec->input, codec->input_length);
    if (length - codec->padding != codec->expected_length) {
        abort();
    }
    return output;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        return 2;
    }
    unsigned char raw[8192];
    unsigned char encoded[11000];
    const int raw_length = load(argv[2], "bin", raw, sizeof(raw));
    const int encoded_length = load(argv[2], "b64", encoded, sizeof(encoded));
    if (raw_length <= 0 || encoded_length <= 0) {
        return 3;
    }
    const int encode = strcmp(argv[1], "encode") == 0;
    const struct codec codec = encode
        ? (struct codec){raw, encoded, raw_length, encoded_length, encoded_length + 1, 0,
                         EVP_EncodeBlock}
        : (struct codec){encoded, raw, encoded_length, raw_length, (encoded_length / 4) * 3,
                         (encoded[encoded_length - 1] == '=') + (encoded[encoded_length - 2] == '='),
                         EVP_DecodeBlock};
    const long rounds = strtol(argv[3], NULL, 10);
    unsigned char *result = encode_or_decode(&codec);
    if (memcmp(result, codec.expected, (size_t)codec.expected_length) != 0) {
        return 4;
    }
    const uint64_t start = nanoseconds();
    for (long round = 0; round < rounds; ++round) {
        free(result);
        result = encode_or_decode(&codec);
    }
    const uint64_t elapsed = nanoseconds() - start;
    if (memcmp(result, codec.expected, (size_t)codec.expected_length) != 0) {
        return 5;
    }
    free(result);
    printf("%llu\n", (unsigned long long)elapsed);
    return 0;
}
