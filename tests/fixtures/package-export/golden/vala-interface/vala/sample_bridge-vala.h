#ifndef FOUNDATION_VALA_BINDING_sample_bridge_H
#define FOUNDATION_VALA_BINDING_sample_bridge_H

#include <glib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "sample_bridge.h"

typedef int32_t (*sample_bridge_vala_callback0)(int32_t);

static inline int32_t sample_bridge_add_vala(int32_t arg0, int32_t arg1) {
    return sample_bridge_add(arg0, arg1);
}

static inline int32_t sample_bridge_apply_vala(sample_bridge_vala_callback0 arg0, int32_t arg1) {
    return sample_bridge_apply(arg0, arg1);
}

static inline void sample_bridge_count_vala(int32_t *arg0) {
    sample_bridge_count(arg0);
}

static inline char *sample_bridge_greeting_vala(const char *arg0) {
    fdn_string arg0_value = fdn_string_static(arg0, strlen(arg0));
    fdn_string result = sample_bridge_greeting(&arg0_value);
    char *copy = g_strndup(result.data, result.length);
    fdn_string_drop(&result);
    return copy;
}

static inline char *sample_bridge_label_vala(void) {
    fdn_string result = sample_bridge_label();
    char *copy = g_strndup(result.data, result.length);
    fdn_string_drop(&result);
    return copy;
}

static inline uint64_t sample_bridge_length_vala(const char *arg0) {
    fdn_string arg0_value = fdn_string_static(arg0, strlen(arg0));
    return sample_bridge_length(&arg0_value);
}

static inline void sample_bridge_make_point_vala(int32_t arg0, int32_t arg1, sample_bridge_Point *result) {
    *result = sample_bridge_make_point(arg0, arg1);
}

static inline void sample_bridge_move_vala(sample_bridge_Point *arg0, int32_t arg1) {
    sample_bridge_move(arg0, arg1);
}

static inline gboolean sample_bridge_raise_vala(gboolean *arg0) {
    bool arg0_value = *arg0 != FALSE;
    bool result = sample_bridge_raise(&arg0_value);
    *arg0 = arg0_value ? TRUE : FALSE;
    return result ? TRUE : FALSE;
}

static inline void sample_bridge_shout_vala(char **arg0) {
    fdn_string arg0_value = fdn_string_static(*arg0, strlen(*arg0));
    sample_bridge_shout(&arg0_value);
    char *arg0_copy = g_strndup(arg0_value.data, arg0_value.length);
    fdn_string_drop(&arg0_value);
    g_free(*arg0);
    *arg0 = arg0_copy;
}

static inline int32_t sample_bridge_sum_vala(const sample_bridge_Point *arg0) {
    return sample_bridge_sum(arg0);
}

#endif
