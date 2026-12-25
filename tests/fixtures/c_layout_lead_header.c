#include "c-layout-header.h"

struct expected_lead {
    uint8_t kind : 4;
    int32_t rest[2];
} __attribute__((aligned(16)));

_Static_assert(sizeof(fdn_struct_0) == sizeof(struct expected_lead), "lead size");
_Static_assert(_Alignof(fdn_struct_0) == _Alignof(struct expected_lead), "lead alignment");
