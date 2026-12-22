#include <stdint.h>

typedef struct { int32_t left, right; } pair;
typedef struct { double real; int32_t code; } real_first;
typedef struct { int64_t code; double real; } integer_first;
typedef struct { float a, b, c; } triple;
typedef struct __attribute__((packed)) { uint8_t tag; int32_t count; uint16_t end; } packet;

_Static_assert(sizeof(packet) == 7, "packed result size");
_Static_assert(sizeof(triple) == 12, "partial second eightbyte");

packet imported_packet(int32_t code) {
    return (packet){9, code, 258};
}

real_first imported_real(int32_t code) {
    return (real_first){-1.75, code};
}

#ifdef CHECK_EXPORTS
extern int foundation_entry(void);
extern pair exported_pair(int32_t, int32_t);
extern real_first exported_real(int32_t);
extern integer_first exported_integer(int64_t);
extern triple exported_triple(int32_t);
extern packet exported_packet(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);

int main(void) {
    for (int i = -128; i < 128; ++i) {
        pair p = exported_pair(i, -i);
        if (p.left != i || p.right != -i) return 11;
        real_first a = exported_real(i);
        if (a.real != 2.25 || a.code != i) return 12;
        integer_first b = exported_integer(INT64_C(0x1234567800000000) + i);
        if (b.code != INT64_C(0x1234567800000000) + i || b.real != -3.5) return 13;
        triple v = exported_triple(i);
        if (v.a != 0.5f || v.b != 2.25f || v.c != -4.5f) return 14;
        packet q = exported_packet(1, 2, 3, 4, 5, 6, i);
        if (q.tag != 7 || q.count != 21 + i || q.end != 513) return 15;
    }
    return foundation_entry();
}
#endif
