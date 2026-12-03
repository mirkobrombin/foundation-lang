#include <stddef.h>

#include "c-layout-header.h"

struct expected_flags {
    uint8_t kind;
    unsigned int mode : 3;
    int level : 5;
    uint16_t tail;
};

union expected_value {
    int64_t integer;
    uint8_t bytes[12];
};

_Static_assert(sizeof(sample_header_flags) == sizeof(struct expected_flags), "flags size");
_Static_assert(sizeof(sample_header_value) == sizeof(union expected_value), "value size");
_Static_assert(sizeof(sample_header_table) == 4 * sizeof(uint16_t), "table size");
_Static_assert(sizeof(sample_header_thread) == sizeof(int32_t), "thread size");

int64_t sample_check(void) {
    sample_header_value.Bytes[0] = 1;
    sample_header_thread += 1;
    return sample_header_flags.Mode + sample_header_flags.Level + sample_header_value.Integer +
           sample_header_table[3] + sample_header_thread + sample_read_flags(&sample_header_flags);
}
