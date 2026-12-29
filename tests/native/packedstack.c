#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

int32_t packed_give(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g,
                    int64_t h, int8_t i, int16_t j, bool k, int32_t l, uint8_t m, int64_t n,
                    uint16_t o, uint32_t p);
double packed_floats(double a, double b, double c, double d, double e, double f, double g,
                     double h, float i, double j, float k, float l, uint8_t m);

int32_t packed_take(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g,
                    int64_t h, int8_t i, int16_t j, bool k, int32_t l, uint8_t m, int64_t n,
                    uint16_t o, uint32_t p) {
    if (a + b + c + d + e + f + g + h != 36) return 1;
    if (i != -9 || j != -1000 || !k || l != -70000) return 2;
    if (m != 250 || n != -5000000000 || o != 65000 || p != 4000000000u) return 3;
    return 0;
}

int32_t packed_loose(int32_t first, ...) {
    va_list list;
    va_start(list, first);
    const int small = va_arg(list, int);
    const double half = va_arg(list, double);
    const int64_t large = va_arg(list, int64_t);
    const int yes = va_arg(list, int);
    va_end(list);
    return first == -1 && small == -2 && half == 0.5 && large == -5000000000 && yes == 1 ? 0 : 1;
}

typedef int64_t (*packed_callback)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t,
                                   void *, int32_t, int32_t, int8_t, bool, float, uint16_t);

int32_t packed_enter(packed_callback callback, void *data) {
    const int64_t sum = callback(1, 2, 3, 4, 5, 6, 7, data, -8, 9, -10, true, 1.5f, 65535);
    return sum == 65562 ? 0 : 1;
}

int32_t packed_drive(void) {
    if (packed_give(1, 2, 3, 4, 5, 6, 7, 8, -9, -1000, true, -70000, 250, -5000000000, 65000,
                    4000000000u) != 0) return 1;
    return packed_floats(1, 2, 3, 4, 5, 6, 7, 8, 9.5f, 10.25, 11.5f, 12.5f, 13) == 93.75 ? 0 : 2;
}
