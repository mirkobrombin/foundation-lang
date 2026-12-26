#include <stdbool.h>
#include <stdint.h>

typedef uint8_t (*transform)(uint8_t value, void *data);

bool small_u8(uint8_t value, uint32_t expected) { return (uint32_t)value == expected; }
bool small_i8(int8_t value, int32_t expected) { return (int32_t)value == expected; }
bool small_u16(uint16_t value, uint32_t expected) { return (uint32_t)value == expected; }
bool small_i16(int16_t value, int32_t expected) { return (int32_t)value == expected; }
uint32_t small_bool(bool value) { return value; }

uint32_t small_callback(transform call, void *data, uint32_t value) {
    return call((uint8_t)value, data);
}

int32_t small_address(int8_t (*call)(const int8_t *), const int8_t *values) {
    return call(values);
}
