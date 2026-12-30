#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KINDS(name, type)                                                                          \
    __attribute__((noinline)) static unsigned name(type value) {                                   \
        unsigned met = 0;                                                                          \
        met |= (unsigned)(__builtin_isnan(value) != 0) << 0;                                       \
        met |= (unsigned)(__builtin_isinf(value) != 0) << 1;                                       \
        met |= (unsigned)(__builtin_isfinite(value) != 0) << 2;                                    \
        met |= (unsigned)(__builtin_isnormal(value) != 0) << 3;                                    \
        met |= (unsigned)(__builtin_issignaling(value) != 0) << 4;                                 \
        met |= (unsigned)(__builtin_issubnormal(value) != 0) << 5;                                 \
        met |= (unsigned)(__builtin_iszero(value) != 0) << 6;                                      \
        met |= (unsigned)__builtin_isfpclass(value, 0x001) << 7;                                   \
        met |= (unsigned)__builtin_isfpclass(value, 0x00c) << 8;                                   \
        met |= (unsigned)__builtin_isfpclass(value, 0x030) << 9;                                   \
        met |= (unsigned)__builtin_isfpclass(value, 0x348) << 10;                                  \
        met |= (unsigned)__builtin_isfpclass(value, 0x0aa) << 11;                                  \
        met |= (unsigned)__builtin_isfpclass(value, 0x3ff) << 12;                                  \
        met |= (unsigned)__builtin_isfpclass(value, 0x3c0) << 13;                                  \
        return met;                                                                                \
    }

KINDS(kindsOfDouble, double)
KINDS(kindsOfFloat, float)

__attribute__((noinline)) static double apart(double value) {
    double whole;
    const double rest = __builtin_modf(value, &whole);
    int power;
    const double part = __builtin_frexp(value, &power);
    return rest * 3 + whole * 5 + part * 7 + power;
}

__attribute__((noinline)) static float apartFloat(float value) {
    float whole;
    const float rest = __builtin_modff(value, &whole);
    return rest * 3 + whole * 5;
}

int main(void) {
    const uint64_t wide[] = {0, 1, 0xfffffffffffff, 0x10000000000000, 0x3ff8000000000000,
        0x7fefffffffffffff, 0x7ff0000000000000, 0x7ff0000000000001, 0x7ff7ffffffffffff,
        0x7ff8000000000000, 0x7fffffffffffffff};
    const uint32_t narrow[] = {0, 1, 0x7fffff, 0x800000, 0x3fc00000, 0x7f7fffff, 0x7f800000, 0x7f800001,
        0x7fbfffff, 0x7fc00000, 0x7fffffff};
    for (int i = 0; i < 22; ++i) {
        const uint64_t large = wide[i % 11] | (i > 10 ? 1ull << 63 : 0);
        const uint32_t small = narrow[i % 11] | (i > 10 ? 1u << 31 : 0);
        double value;
        float other;
        memcpy(&value, &large, 8);
        memcpy(&other, &small, 4);
        printf("%x %x\n", kindsOfDouble(value), kindsOfFloat(other));
    }
    for (int i = -4; i < 5; ++i) printf("%.6f %.4f\n", apart(i * 2.71875), (double)apartFloat((float)i * 1.375f));
    return 0;
}
