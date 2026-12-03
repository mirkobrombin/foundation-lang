#ifndef FOUNDATION_VALA_BINDING_sample_native_H
#define FOUNDATION_VALA_BINDING_sample_native_H

#include <glib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "sample_native.h"

typedef int32_t (*sample_native_vala_callback0)(const sample_native_NativeContext *);
typedef int32_t (*sample_native_vala_callback1)(const sample_native_NativeScale *);
typedef int32_t (*sample_native_vala_callback2)(int32_t);

static inline int32_t sample_apply_vala(int32_t arg0) {
    return sample_apply(arg0);
}

static inline int32_t sample_callback_vala(int32_t arg0) {
    return sample_callback(arg0);
}

static inline int32_t sample_increment_vala(int32_t arg0) {
    return sample_increment(arg0);
}

static inline int32_t sample_invoke_vala(sample_native_vala_callback2 arg0, int32_t arg1) {
    return sample_invoke(arg0, arg1);
}

static inline int32_t sample_round_trip_vala(int32_t arg0) {
    return sample_round_trip(arg0);
}

static inline void sample_shift_vala(const sample_native_NativePoint * arg0, sample_native_NativePoint * arg1, int32_t arg2) {
    sample_shift(arg0, arg1, arg2);
}

static inline double sample_sine_vala(double arg0) {
    return sample_sine(arg0);
}

#endif
