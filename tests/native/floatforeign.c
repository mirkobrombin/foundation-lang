#include <stdint.h>

double measure_values(float a, int32_t b, double c, int32_t d,
                      float e, int32_t f, double g, int32_t h,
                      float i, int32_t j, double k, int32_t l,
                      float m, int32_t n, double o, float p, double q) {
    if (a != 1.25f || b != 2 || c != 3.25 || d != 4 ||
        e != 5.25f || f != 6 || g != 7.25 || h != 8 ||
        i != 9.25f || j != 10 || k != 11.25 || l != 12 ||
        m != 13.25f || n != 14 || o != 15.25 || p != 16.25f || q != 17.25) {
        return 0.0;
    }
    return -4.25;
}

float narrow_value(double value, float factor) {
    return (float)value * factor;
}
