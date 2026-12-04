#include <stddef.h>
#include <stdint.h>

struct Flags {
    uint8_t Kind;
    uint32_t Mode : 3;
    int32_t Level : 5;
    uint32_t Count : 20;
    uint16_t Tail;
    uint64_t Wide : 12;
    uint64_t Huge : 60;
};

struct Point {
    int32_t X;
    int32_t Y;
};

union Value {
    int64_t Integer;
    double Real;
    uint8_t Bytes[12];
    struct Point Pair;
};

struct Tagged {
    uint32_t Tag;
    union Value Payload;
};

#if defined(_MSC_VER)
#pragma pack(push, 1)
struct Packed {
#else
struct __attribute__((packed)) Packed {
#endif
    uint8_t Head;
    uint16_t Low : 4;
    uint16_t High : 9;
    uint32_t Next;
};
#if defined(_MSC_VER)
#pragma pack(pop)
#endif

extern const struct Flags sample_flags_defaults;
extern const union Value sample_value_default;

size_t reference_size(int32_t which) {
    switch (which) {
    case 0:
        return sizeof(struct Flags);
    case 1:
        return _Alignof(struct Flags);
    case 2:
        return offsetof(struct Flags, Tail);
    case 3:
        return sizeof(union Value);
    case 4:
        return _Alignof(union Value);
    case 5:
        return offsetof(struct Tagged, Payload);
    case 6:
        return sizeof(struct Tagged);
    case 7:
        return sizeof(struct Packed);
    case 8:
        return offsetof(struct Packed, Next);
    default:
        return 0;
    }
}

void reference_fill(struct Flags *flags) {
    flags->Kind = 200;
    flags->Mode = 5;
    flags->Level = -7;
    flags->Count = 1000000;
    flags->Tail = 65535;
    flags->Wide = 4095;
    flags->Huge = (UINT64_C(1) << 59) + 3;
}

static int64_t read_flags(const struct Flags *flags, int32_t field) {
    switch (field) {
    case 0:
        return flags->Kind;
    case 1:
        return flags->Mode;
    case 2:
        return flags->Level;
    case 3:
        return flags->Count;
    case 4:
        return flags->Tail;
    case 5:
        return (int64_t)flags->Wide;
    default:
        return (int64_t)flags->Huge;
    }
}

int64_t reference_read(const struct Flags *flags, int32_t field) {
    return read_flags(flags, field);
}

int64_t reference_default(int32_t field) {
    return read_flags(&sample_flags_defaults, field);
}

int64_t reference_value_default(void) {
    return sample_value_default.Pair.Y;
}

void reference_union(union Value *value) {
    value->Pair.X = 1;
    value->Pair.Y = 2;
}

int64_t reference_packed(const struct Packed *packed) {
    return (int64_t)packed->Head * 1000000 + (int64_t)packed->Low * 10000 +
           (int64_t)packed->High * 10 + (int64_t)(packed->Next == 0xdeadbeef);
}
