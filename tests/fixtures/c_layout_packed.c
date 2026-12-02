#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define PACKED_BEGIN __pragma(pack(push, 1))
#define PACKED_END __pragma(pack(pop))
#define PACKED
#else
#define PACKED_BEGIN
#define PACKED_END
#define PACKED __attribute__((packed))
#endif

PACKED_BEGIN
struct header {
    uint8_t tag;
    uint32_t length;
    uint16_t kind;
} PACKED;

struct marked {
    uint8_t tag;
    _Alignas(4) uint32_t value;
    uint8_t tail;
} PACKED;
PACKED_END

struct wide {
    _Alignas(16) uint8_t small;
    struct header inner;
};

struct event {
    uint16_t kind;
    uint32_t values[];
};

struct record {
    uint32_t count;
    uint8_t bytes[];
};

struct holder {
    uint8_t lead;
    struct header packed;
    struct header items[2];
};

void foundation_native_fill(struct header *header, struct holder *holder) {
    header->length = 0x01020304u;
    header->kind = 0x0201u;
    holder->packed.length = 70000u;
    holder->items[1].length = 80000u;
}

size_t foundation_native_layout(int32_t which) {
    switch (which) {
    case 0:
        return sizeof(struct header);
    case 1:
        return _Alignof(struct header);
    case 2:
        return offsetof(struct header, length);
    case 3:
        return offsetof(struct header, kind);
    case 4:
        return sizeof(struct marked);
    case 5:
        return _Alignof(struct marked);
    case 6:
        return offsetof(struct marked, value);
    case 7:
        return offsetof(struct marked, tail);
    case 8:
        return sizeof(struct wide);
    case 9:
        return _Alignof(struct wide);
    case 10:
        return offsetof(struct wide, inner);
    case 11:
        return sizeof(struct event);
    case 12:
        return _Alignof(struct event);
    case 13:
        return offsetof(struct event, values);
    case 14:
        return sizeof(struct holder);
    case 15:
        return offsetof(struct holder, items);
    case 16:
        return offsetof(struct holder, packed.kind);
    case 17:
        return sizeof(struct record);
    case 18:
        return offsetof(struct record, bytes);
    default:
        return 0;
    }
}
