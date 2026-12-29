#ifndef FOUNDATION_WINDOW_PAINT_H
#define FOUNDATION_WINDOW_PAINT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PAINT_ATLAS_SIZE 1024

/* One thing that the shaders draw, in the pixels of the target. The part b depends on the kind. */
enum paint_kind { PAINT_BOX = 0, PAINT_QUAD = 1, PAINT_GLYPH = 2 };

typedef struct paint_shape {
    /* x, y, width and height, or the first two corners of a quad. */
    float a[4];
    /* Radius, round, cut and lean of a box, the other corners of a quad, or the atlas area. */
    float b[4];
    /* The kind, and for a glyph its lean and the middle of its line. For a box, the direction and the
       distance from its middle of the line where its sheen begins. */
    float c[4];
    /* The place and the radius of the light on a box, and how thick a ring is. */
    float d[4];
    uint8_t color[4];
    uint8_t fold[4];
    uint8_t sheen[4];
} paint_shape;

typedef struct paint_glyph {
    uint64_t key;
    uint16_t x, y, width, height;
    float left, top;
} paint_glyph;

typedef struct paint {
    paint_shape* shapes;
    size_t count;
    size_t capacity;
    float scale;
    /* The letters that were drawn once, as coverage from 0 to 255. */
    uint8_t* atlas;
    bool atlas_changed;
    bool atlas_full;
    int pen_x, pen_y, shelf;
    paint_glyph* glyphs;
    size_t glyph_count;
    size_t glyph_capacity;
} paint;

typedef struct paint_text {
    float x, y, width, height, size, spacing, lean, shift;
    int32_t weight;
    bool mono;
    bool clip;
} paint_text;

bool paint_open(paint* out);
void paint_close(paint* out);
void paint_begin(paint* out, float scale);
/* The place is x, y, width, height, radius, round, cut, lean, the line of the sheen, the light and the
   ring, as in the parts a to d of a shape. */
bool paint_box(paint* out, const float place[15], uint32_t color, uint32_t fold, uint32_t sheen);
bool paint_quad(paint* out, const float corners[8], uint32_t color);
bool paint_words(paint* out, const paint_text* style, const char* text, size_t length,
                 uint32_t color);
float paint_measure(const char* text, size_t length, float size, int32_t weight, bool mono,
                    float spacing);

#endif
