#include "foundation/runtime.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct kinds_point {
    int32_t x;
    double y;
} kinds_point;

typedef int32_t (*kinds_step)(int32_t);

static int32_t kinds_double(int32_t value) { return value * 2; }

double kinds_blend(double a, float b, int32_t c, double d, double e, double f, double g,
                   double h, double i, double j, float k, int64_t l, uint8_t m, int16_t n,
                   uint32_t o, size_t p, bool q, int32_t r, double s) {
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 +
           k * 11 + (double)l * 12 + m * 13 + n * 14 + o * 15 + (double)p * 16 + q * 17 +
           r * 18 + s * 19;
}

/* The callee leaves the unused high bits of a narrow result undefined. */
int8_t kinds_i8(uint64_t value) { return (int8_t)value; }
uint8_t kinds_u8(uint64_t value) { return (uint8_t)value; }
int16_t kinds_i16(uint64_t value) { return (int16_t)value; }
uint16_t kinds_u16(uint64_t value) { return (uint16_t)value; }
uint32_t kinds_u32(uint64_t value) { return (uint32_t)value; }
int64_t kinds_i64(uint64_t value) { return (int64_t)value; }
uint64_t kinds_u64(uint64_t value) { return value; }
ptrdiff_t kinds_isize(uint64_t value) { return (ptrdiff_t)value; }
size_t kinds_usize(uint64_t value) { return (size_t)value; }
bool kinds_bool(uint64_t value) { return value > 3; }
float kinds_f32(uint64_t value) { return (float)value / 4; }
double kinds_f64(uint64_t value) { return (double)value / 8; }

int8_t kinds_plain_i8(uint64_t value) { return (int8_t)value; }
uint8_t kinds_plain_u8(uint64_t value) { return (uint8_t)value; }
int16_t kinds_plain_i16(uint64_t value) { return (int16_t)value; }
uint16_t kinds_plain_u16(uint64_t value) { return (uint16_t)value; }

uint8_t *kinds_allocate(size_t count, uint8_t fill) {
    uint8_t *block = malloc(count);
    if (block != NULL) {
        memset(block, fill, count);
    }
    return block;
}

const uint8_t *kinds_skip(const uint8_t *block, size_t count) { return block + count; }

int32_t kinds_sum(const uint8_t *block, size_t count) {
    int32_t total = 0;
    for (size_t index = 0; index < count; index += 1) {
        total += block[index];
    }
    return total;
}

void kinds_release(uint8_t *block) { free(block); }

void kinds_edit(int32_t *integer, bool *flag, double *real, uint8_t *byte) {
    *integer += 1;
    *flag = !*flag;
    *real *= 2;
    *byte += 3;
}

double kinds_read(const kinds_point *point) { return point->x + point->y; }

void kinds_move(kinds_point *point, int32_t x, double y) {
    point->x += x;
    point->y += y;
}

size_t kinds_length(const fdn_string *text, int32_t extra) { return text->length + (size_t)extra; }

kinds_step kinds_choose(bool wide) { return wide ? kinds_double : NULL; }

int32_t kinds_apply(kinds_step step, int32_t value) { return step(value); }

fdn_string kinds_text(double scale, uint64_t count) {
    return fdn_string_static("scaled text", (size_t)(scale * (double)count));
}

typedef fdn_string (*kinds_label)(int32_t, double, void *);

fdn_string kinds_describe(int32_t value, double scale, void *data, kinds_label label) {
    return label(value + 1, scale * 2.0, data);
}

void kinds_send(float a, int32_t b, const uint8_t *c, double d, uint64_t e, uint64_t f, uint64_t g,
                uint64_t h, uint8_t i, double *out, fdn_reactor_operation *operation) {
    *out = a + b + c[0] + d + (double)(e + f + g + h) + i;
    fdn_reactor_complete(operation, (int32_t)*out);
}

void kinds_ping(int32_t *count, fdn_reactor_operation *operation) {
    *count += 1;
    fdn_reactor_complete(operation, *count);
}

typedef struct kinds_feature_value {
    uint32_t tag;
    uint32_t value;
    uint32_t start;
    uint32_t end;
} kinds_feature_value;

int32_t kinds_feature(const uint8_t *text, int32_t length, kinds_feature_value *slot) {
    if (text == NULL || length % 2 == 0) return 0;
    slot->tag = (uint32_t)length;
    slot->end = 2;
    return 1;
}

static int32_t kinds_pauses;

void kinds_pause(void) { kinds_pauses += 1; }

void kinds_tick(fdn_reactor_operation *operation) {
    fdn_reactor_complete(operation, kinds_pauses);
}
