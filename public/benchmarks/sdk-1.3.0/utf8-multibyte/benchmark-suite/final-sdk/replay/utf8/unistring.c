#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern const uint8_t *u8_check(const uint8_t *input, size_t length);

bool fdn_utf8_valid(const char *input, size_t length) {
    return u8_check((const uint8_t *)input, length) == NULL;
}
