#include <stddef.h>

#include "c-layout-header.h"

struct expected_packed {
    uint8_t tag;
    _Alignas(4) uint32_t value;
    uint16_t tail;
} __attribute__((packed));

struct expected_wide {
    _Alignas(16) uint8_t small;
    struct expected_packed inner;
};

struct expected_event {
    uint16_t kind;
    uint32_t name[];
};

_Static_assert(sizeof(fdn_struct_1) == sizeof(struct expected_packed), "packed size");
_Static_assert(_Alignof(fdn_struct_1) == _Alignof(struct expected_packed), "packed alignment");
_Static_assert(offsetof(fdn_struct_1, Value) == offsetof(struct expected_packed, value),
               "value offset");
_Static_assert(offsetof(fdn_struct_1, Tail) == offsetof(struct expected_packed, tail),
               "tail offset");
_Static_assert(sizeof(fdn_struct_0) == sizeof(struct expected_wide), "wide size");
_Static_assert(_Alignof(fdn_struct_0) == _Alignof(struct expected_wide), "wide alignment");
_Static_assert(offsetof(fdn_struct_0, Inner) == offsetof(struct expected_wide, inner),
               "inner offset");
_Static_assert(sizeof(fdn_struct_2) == sizeof(struct expected_event), "event size");
_Static_assert(offsetof(fdn_struct_2, Name) == offsetof(struct expected_event, name),
               "flexible offset");
