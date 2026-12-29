/* Letters of every script, from the fonts of the system. The library foundation_letters, which the
   SDK ships for its own system, gives the functions. */
#ifndef FOUNDATION_WINDOW_LETTERS_H
#define FOUNDATION_WINDOW_LETTERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct foundation_letters_font foundation_letters_font;

/* A letter of a font at its place in a line, in pixels. The place counts from the pen, to the right
   and down, and start is the first byte of the text that the letter belongs to. */
typedef struct foundation_letters_glyph {
    uint32_t glyph;
    uint32_t start;
    float x, y;
    float advance;
} foundation_letters_glyph;

enum foundation_letters_kind {
    /* One byte for each pixel, which says how much of it the letter covers. */
    FOUNDATION_LETTERS_MASK,
    /* Blue, green, red and alpha for each pixel, multiplied by alpha. */
    FOUNDATION_LETTERS_COLORS,
    /* The bytes of a PNG file, to be made as wide and as high as the picture says. */
    FOUNDATION_LETTERS_PNG,
};

typedef struct foundation_letters_picture {
    enum foundation_letters_kind kind;
    const uint8_t* bytes;
    size_t size;
    int32_t width, height, stride;
    /* The place of the upper left corner from the pen. */
    float left, top;
    void* owner;
} foundation_letters_picture;

/* Opens one font of a file, with the weight that its letters should have. */
foundation_letters_font* foundation_letters_open(const char* path, uint32_t index, int32_t weight);
/* The same for the bytes of a file, which have to stay. */
foundation_letters_font* foundation_letters_open_bytes(const uint8_t* bytes, size_t size);
void foundation_letters_close(foundation_letters_font* font);
/* The number of fonts in a file, or 0 when it has none. */
uint32_t foundation_letters_count(const char* path);
/* The number of the font with a PostScript name in a file, or 0. */
uint32_t foundation_letters_find(const char* path, const char* name);
bool foundation_letters_has(const foundation_letters_font* font, uint32_t letter);
/* Whether the letters of a font are pictures with colors. */
bool foundation_letters_colors(const foundation_letters_font* font);
/* Finds the letters of the part of a text between two bytes. Returns how many there are, which can
   be more than the room. */
size_t foundation_letters_shape(foundation_letters_font* font, const char* text, size_t length,
                                size_t from, size_t to, float size, bool right_to_left,
                                const char* language, foundation_letters_glyph* glyphs,
                                size_t room);
/* Draws one letter. Move is the part of a pixel that it goes to the right. */
bool foundation_letters_draw(foundation_letters_font* font, uint32_t glyph, float size, float move,
                             foundation_letters_picture* picture);
void foundation_letters_release(foundation_letters_picture* picture);

#ifdef __cplusplus
}
#endif

#endif
