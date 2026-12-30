#ifndef FOUNDATION_WINDOW_PAINT_H
#define FOUNDATION_WINDOW_PAINT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PAINT_ATLAS_SIZE 1024

/* One thing that the shaders draw, in the pixels of the target. The part b depends on the kind. */
enum paint_kind { PAINT_BOX = 0, PAINT_QUAD = 1, PAINT_GLYPH = 2, PAINT_COLORS = 3 };

typedef struct paint_shape {
    /* x, y, width and height, or the first two corners of a quad. */
    float a[4];
    /* Radius, round, cut and lean of a box, the other corners of a quad, or the atlas area. */
    float b[4];
    /* The kind, and for a glyph its lean and the middle of its line. For a box, the direction and the
       distance from its middle of the line where its sheen begins. A glyph with colors has four areas
       in the atlas, for red, green, blue and alpha, and the last number is the way between two. */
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
    bool colors;
} paint_glyph;

/* The shapes from one on, which show only in an area of the target in pixels. A width below zero is for
   the whole target. */
typedef struct paint_part {
    uint32_t first;
    int32_t x, y, width, height;
} paint_part;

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
    /* The parts of the shapes that go in one drawing each. The last one goes to the end. */
    paint_part* parts;
    size_t part_count, part_capacity;
} paint;

typedef struct paint_text {
    float x, y, width, height, size, spacing, lean, shift;
    int32_t weight;
    bool mono;
    bool clip;
    bool right_to_left;
} paint_text;

/* A piece of a text that the fonts of the package cannot write by themselves. In a window it is one
   letter of a font, and on a page a word or a letter that the browser draws. */
typedef struct paint_piece {
    uint32_t font, glyph;
    /* The bytes of the text that it stands for, and whether these are a picture with colors. */
    uint32_t start, end;
    bool emoji;
    /* Its place from the pen, to the right and down, and how far the pen goes. */
    float x, y, advance;
} paint_piece;

typedef struct paint_picture {
    /* One byte for each pixel, or red, green, blue and alpha that are multiplied by alpha. */
    const uint8_t* bytes;
    bool colors;
    int width, height, stride;
    float left, top;
} paint_picture;

typedef struct paint_font {
    float size, spacing;
    int32_t weight;
    bool mono;
} paint_font;

bool paint_open(paint* out);
void paint_close(paint* out);
void paint_begin(paint* out, float scale);
/* The place is x, y, width, height, radius, round, cut, lean, the line of the sheen, the light and the
   ring, as in the parts a to d of a shape. */
bool paint_box(paint* out, const float place[15], uint32_t color, uint32_t fold, uint32_t sheen);
/* Hides what comes after it outside of an area. A width below zero ends that. */
bool paint_clip(paint* out, float x, float y, float width, float height);
/* How many shapes a part has. */
uint32_t paint_part_size(const paint* out, size_t part);
bool paint_quad(paint* out, const float corners[8], uint32_t color);
bool paint_words(paint* out, const paint_text* style, const char* text, size_t length,
                 uint32_t color);
float paint_measure(const char* text, size_t length, float size, int32_t weight, bool mono,
                    float spacing);
/* The file of one of the fonts of the package: normal, heavy and, in a window, with letters of one
   width. */
const uint8_t* paint_font_file(int font, size_t* size);
/* Takes the file of the font with letters of one width of a page, which has to stay in memory. */
bool paint_font_mono(const uint8_t* file);
int paint_font_for(int32_t weight, bool mono);
/* Reads one letter of UTF-8. A wrong byte counts as one unknown letter. */
uint32_t paint_letter(const char* text, size_t length, size_t* at);
/* Whether a letter belongs to the one before it. */
bool paint_joins(uint32_t letter, uint32_t before);
bool paint_emoji(uint32_t letter, uint32_t next);

/* These three come from words.c in a window and from page.c on a page. The pieces are from the left
   to the right, and stay until the next call. */
size_t words_split(const paint_font* font, const char* text, size_t length, size_t from, size_t to,
                   bool right_to_left, const paint_piece** pieces);
uint64_t words_name(const paint_font* font, const char* text, const paint_piece* piece);
bool words_picture(const paint_font* font, const char* text, const paint_piece* piece, float move,
                   paint_picture* picture);

#endif
