#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { int32_t a; } i1;
typedef struct { int32_t a, b, c; } i3;
typedef struct { float a, b; } f2;
typedef struct { float a, b, c; } f3;
typedef struct { double a, b; } d2;
typedef struct { int64_t a; double b; } mixed;
typedef struct { int64_t a, b, c; } big;
typedef struct { uint8_t bytes[3]; } u3;
typedef struct { double a, b, c, d; } h4;
typedef struct { float a; double b; } fd;
typedef struct { const uint8_t *base; size_t len; } vec;
typedef struct { f2 point; float z; } nested;
typedef struct { bool flags[3]; uint8_t count; } flags;

static const uint8_t buffer[5] = {1, 2, 3, 4, 5};

i1 struct_result_i1(int32_t seed) { return (i1){seed}; }
i3 struct_result_i3(int32_t seed) { return (i3){seed, seed + 1, seed + 2}; }
f2 struct_result_f2(int32_t seed) { return (f2){seed + 0.5f, seed + 1.5f}; }
f3 struct_result_f3(int32_t seed) { return (f3){seed + 0.5f, seed + 1.5f, seed + 2.5f}; }
d2 struct_result_d2(int32_t seed) { return (d2){seed + 0.25, seed + 1.25}; }
mixed struct_result_mixed(int32_t seed) { return (mixed){seed, seed + 0.75}; }
big struct_result_big(int32_t seed) { return (big){seed, seed * 2, seed * 3}; }
u3 struct_result_u3(int32_t seed) { return (u3){{(uint8_t)seed, (uint8_t)(seed + 1), (uint8_t)(seed + 2)}}; }
h4 struct_result_h4(int32_t seed) { return (h4){seed, seed + 1, seed + 2, seed + 3}; }
fd struct_result_fd(int32_t seed) { return (fd){seed + 0.5f, seed + 0.125}; }
vec struct_result_vec(void) { return (vec){buffer, sizeof buffer}; }
nested struct_result_nested(int32_t seed) { return (nested){{seed + 0.5f, seed + 1.5f}, seed + 2.5f}; }
flags struct_result_flags(void) { return (flags){{true, false, true}, 2}; }
int32_t struct_result_is_buffer(const uint8_t *base) { return base == buffer; }

i3 struct_result_export_i3(int32_t seed);
f3 struct_result_export_f3(int32_t seed);
mixed struct_result_export_mixed(int32_t seed);
big struct_result_export_big(int32_t seed);
h4 struct_result_export_h4(int32_t seed);
u3 struct_result_export_u3(int32_t seed);

int32_t struct_result_check_exports(void) {
    int32_t passed = 0;
    i3 a = struct_result_export_i3(10);
    passed += a.a == 10 && a.b == 11 && a.c == 12;
    f3 b = struct_result_export_f3(4);
    passed += b.a == 0.5f && b.b == 1.5f && b.c == 2.5f;
    mixed c = struct_result_export_mixed(9);
    passed += c.a == 9 && c.b == 0.75;
    big d = struct_result_export_big(7);
    passed += d.a == 7 && d.b == 14 && d.c == 21;
    h4 e = struct_result_export_h4(3);
    passed += e.a == 1.0 && e.b == 2.0 && e.c == 3.0 && e.d == 4.0;
    u3 f = struct_result_export_u3(40);
    passed += f.bytes[0] == 40 && f.bytes[1] == 41 && f.bytes[2] == 42;
    return passed;
}
