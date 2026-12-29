#include "foundation/runtime_core.h"

#include <string.h>

/* How many callers have this name. Every frame holds plain texts, whatever the backend links. */
int32_t count_named_frames(const fdn_string *name) {
    const fdn_frame *frame;
    int32_t count = 0;
    for (frame = fdn_frame_current(); frame != NULL; frame = frame->previous) {
        if (frame->native_boundary > 1 || strstr(frame->source_file, "namedframes.fn") == NULL ||
            frame->line == 0) {
            return -1;
        }
        if (frame->native_boundary == 0 && strcmp(frame->package_name, "main") == 0 &&
            strlen(frame->function_name) == name->length &&
            memcmp(frame->function_name, name->data, name->length) == 0) {
            ++count;
        }
    }
    return count;
}
