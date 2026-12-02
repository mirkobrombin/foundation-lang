#include <stddef.h>

#include "c-layout-header.h"

struct expected_inner {
    uint16_t values[2][3];
};

struct expected_record {
    uint8_t tag;
    uint8_t name[4];
    struct expected_inner nested[2];
};

_Static_assert(sizeof(fdn_struct_0) == sizeof(struct expected_record), "record size");
_Static_assert(_Alignof(fdn_struct_0) == _Alignof(struct expected_record), "record alignment");
_Static_assert(offsetof(fdn_struct_0, Name) == offsetof(struct expected_record, name),
               "name offset");
_Static_assert(offsetof(fdn_struct_0, Nested) == offsetof(struct expected_record, nested),
               "nested offset");
_Static_assert(sizeof(((fdn_struct_0 *)0)->Name) == 4, "name length");
_Static_assert(sizeof(((fdn_struct_1 *)0)->Values) == 12, "values length");
