#include "foundation/runtime_core.h"

#include <string.h>

typedef struct {
    float x;
    float y;
} Point;

int32_t foundation_entry(void);
int32_t exported_add(int32_t left, int32_t right);
void exported_adjust(int32_t *value);
float exported_sum(const Point *point);
double exported_measure(float a, int32_t b, double c, int32_t d,
                        float e, int32_t f, double g, int32_t h,
                        float i, int32_t j, double k, int32_t l,
                        float m, int32_t n, double o, float p, double q);
fdn_string exported_message(const fdn_string *prefix, int32_t a, int32_t b,
                            int32_t c, int32_t d, int32_t e);

static const char *expected_boundary;

int32_t check_export_frame(void) {
    const fdn_frame *frame = fdn_frame_current();
    if (!frame || !frame->native_boundary) return 1;
    frame = frame->previous;
    if (!frame || frame->native_boundary) return 1;
    while (frame && !frame->native_boundary) frame = frame->previous;
    if (!frame || frame->previous || frame->package_name) return 2;
    if (!frame->line || !frame->column || !strstr(frame->source_file, "exportfunctions.fn")) {
        return 3;
    }
    return strcmp(frame->function_name, expected_boundary);
}

int main(void) {
    if (foundation_entry() != 0 || fdn_frame_current()) return 1;
    expected_boundary = "exported_add";
    if (exported_add(-5, 47) != 42 || fdn_frame_current()) return 2;
    expected_boundary = "exported_adjust";
    int32_t value = 38;
    exported_adjust(&value);
    if (value != 42 || fdn_frame_current()) return 3;
    const Point point = {1.25f, 2.5f};
    if (exported_sum(&point) != 3.75f || fdn_frame_current()) return 4;
    if (exported_measure(1.25f, 2, 3.25, 4, 5.25f, 6, 7.25, 8, 9.25f, 10, 11.25,
                         12, 13.25f, 14, 15.25, 16.25f, 17.25) != 14.0 || fdn_frame_current()) {
        return 5;
    }
    const fdn_string prefix = fdn_string_static("hello", 5);
    fdn_string message = exported_message(&prefix, 1, 2, 3, 4, 5);
    const int valid = message.length == 6 && memcmp(message.data, "hello!", 6) == 0;
    fdn_string_drop(&message);
    if (!valid || fdn_frame_current()) return 6;
    return 0;
}
