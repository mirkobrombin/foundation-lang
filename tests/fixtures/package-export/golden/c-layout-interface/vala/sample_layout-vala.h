#ifndef FOUNDATION_VALA_BINDING_sample_layout_H
#define FOUNDATION_VALA_BINDING_sample_layout_H

#include <glib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "sample_layout.h"

static inline void sample_layout_make_vala(uint8_t arg0, sample_layout_Packet *result) {
    *result = sample_layout_make(arg0);
}

#endif
