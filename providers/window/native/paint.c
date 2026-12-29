/* The letters and the list of shapes of a window. It is the same for every system and for pages. */
#include "paint.h"

#if defined(FOUNDATION_FREESTANDING)
#include "page.h"
#else
#include <math.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "../../sdl/native/vendor/dejavu_sans_mono.inc"
#include "../../sdl/native/vendor/inter_regular.inc"
#include "../../sdl/native/vendor/inter_semibold.inc"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "vendor/stb_truetype.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

static stbtt_fontinfo fonts[3];
static bool fonts_ready;

static bool open_fonts(void) {
    if (!fonts_ready)
        fonts_ready = stbtt_InitFont(&fonts[0], foundation_inter_regular_ttf, 0) &&
                      stbtt_InitFont(&fonts[1], foundation_inter_semibold_ttf, 0) &&
                      stbtt_InitFont(&fonts[2], foundation_dejavu_mono_ttf, 0);
    return fonts_ready;
}

static int font_for(int32_t weight, bool mono) {
    return mono ? 2 : weight >= 600 ? 1 : 0;
}

/* Reads one letter of UTF-8. A wrong byte counts as one unknown letter. */
static int next_letter(const char* text, size_t length, size_t* at) {
    const unsigned char* bytes = (const unsigned char*)text;
    unsigned char first = bytes[(*at)++];
    int more = first < 0x80 ? 0 : (first & 0xE0) == 0xC0 ? 1 : (first & 0xF0) == 0xE0 ? 2
               : (first & 0xF8) == 0xF0 ? 3 : -1;
    int letter = more == 0 ? first : more < 0 ? 0xFFFD : first & (0x3F >> more);
    for (; more > 0; more--) {
        if (*at >= length || (bytes[*at] & 0xC0) != 0x80)
            return 0xFFFD;
        letter = letter << 6 | (bytes[(*at)++] & 0x3F);
    }
    return letter;
}

float paint_measure(const char* text, size_t length, float size, int32_t weight, bool mono,
                    float spacing) {
    size_t at = 0;
    int before = -1;
    float width = 0;
    if (!open_fonts())
        return 0;
    const stbtt_fontinfo* font = &fonts[font_for(weight, mono)];
    float scale = stbtt_ScaleForMappingEmToPixels(font, size);
    while (at < length) {
        int glyph = stbtt_FindGlyphIndex(font, next_letter(text, length, &at));
        int advance, bearing;
        if (before >= 0)
            width += scale * (float)stbtt_GetGlyphKernAdvance(font, before, glyph);
        stbtt_GetGlyphHMetrics(font, glyph, &advance, &bearing);
        width += scale * (float)advance + spacing;
        before = glyph;
    }
    return width;
}

bool paint_open(paint* out) {
    memset(out, 0, sizeof *out);
    out->atlas = malloc((size_t)PAINT_ATLAS_SIZE * PAINT_ATLAS_SIZE);
    if (out->atlas == NULL || !open_fonts()) {
        paint_close(out);
        return false;
    }
    out->atlas_full = true;
    paint_begin(out, 1);
    return true;
}

void paint_close(paint* out) {
    free(out->shapes);
    free(out->atlas);
    free(out->glyphs);
    memset(out, 0, sizeof *out);
}

void paint_begin(paint* out, float scale) {
    out->count = 0;
    out->scale = scale;
    if (!out->atlas_full)
        return;
    memset(out->atlas, 0, (size_t)PAINT_ATLAS_SIZE * PAINT_ATLAS_SIZE);
    out->atlas_full = false;
    out->atlas_changed = true;
    out->pen_x = out->pen_y = 1;
    out->shelf = 0;
    out->glyph_count = 0;
}

static paint_shape* add_shape(paint* out) {
    if (out->count == out->capacity) {
        size_t capacity = out->capacity == 0 ? 256 : out->capacity * 2;
        paint_shape* shapes = realloc(out->shapes, capacity * sizeof *shapes);
        if (shapes == NULL)
            return NULL;
        out->shapes = shapes;
        out->capacity = capacity;
    }
    paint_shape* shape = &out->shapes[out->count++];
    memset(shape, 0, sizeof *shape);
    return shape;
}

/* The bytes are red, green, blue and alpha, from the lowest one. */
static void put_color(uint8_t bytes[4], uint32_t color) {
    for (int i = 0; i < 4; i++)
        bytes[i] = (uint8_t)(color >> (8 * i));
}

bool paint_box(paint* out, const float place[15], uint32_t color, uint32_t fold, uint32_t sheen) {
    paint_shape* shape = add_shape(out);
    if (shape == NULL)
        return false;
    for (int i = 0; i < 4; i++)
        shape->a[i] = place[i] * out->scale;
    float most = fminf(shape->a[2], shape->a[3]) / 2;
    shape->b[0] = fminf(place[4] * out->scale, most);
    shape->b[1] = fminf(place[5] * out->scale, most);
    shape->b[2] = fminf(place[6] * out->scale, most * 2);
    shape->b[3] = place[7];
    shape->c[0] = PAINT_BOX;
    shape->c[1] = place[8];
    shape->c[2] = place[9];
    shape->c[3] = place[10] * out->scale;
    for (int i = 0; i < 4; i++)
        shape->d[i] = place[11 + i] * out->scale;
    put_color(shape->color, color);
    put_color(shape->fold, fold);
    put_color(shape->sheen, sheen);
    return true;
}

bool paint_quad(paint* out, const float corners[8], uint32_t color) {
    paint_shape* shape = add_shape(out);
    if (shape == NULL)
        return false;
    for (int i = 0; i < 4; i++) {
        shape->a[i] = corners[i] * out->scale;
        shape->b[i] = corners[i + 4] * out->scale;
    }
    shape->c[0] = PAINT_QUAD;
    put_color(shape->color, color);
    return true;
}

static size_t glyph_slot(const paint_glyph* glyphs, size_t capacity, uint64_t key) {
    size_t slot = (size_t)((key * UINT64_C(0x9E3779B97F4A7C15)) >> 40) & (capacity - 1);
    while (glyphs[slot].key != 0 && glyphs[slot].key != key)
        slot = (slot + 1) & (capacity - 1);
    return slot;
}

static bool room_for_glyph(paint* out) {
    if (out->glyph_capacity == 0 || out->glyph_count == 0) {
        size_t capacity = out->glyph_capacity == 0 ? 512 : out->glyph_capacity;
        if (out->glyphs == NULL)
            out->glyphs = malloc(capacity * sizeof *out->glyphs);
        if (out->glyphs == NULL)
            return false;
        memset(out->glyphs, 0, capacity * sizeof *out->glyphs);
        out->glyph_capacity = capacity;
        return true;
    }
    if (out->glyph_count * 2 < out->glyph_capacity)
        return true;
    size_t capacity = out->glyph_capacity * 2;
    paint_glyph* glyphs = calloc(capacity, sizeof *glyphs);
    if (glyphs == NULL)
        return false;
    for (size_t i = 0; i < out->glyph_capacity; i++)
        if (out->glyphs[i].key != 0)
            glyphs[glyph_slot(glyphs, capacity, out->glyphs[i].key)] = out->glyphs[i];
    free(out->glyphs);
    out->glyphs = glyphs;
    out->glyph_capacity = capacity;
    return true;
}

/* Finds a letter in the atlas, or draws it there. A letter has four places between two pixels. */
static const paint_glyph* find_glyph(paint* out, int font, int glyph, float size, int step) {
    uint64_t key = (uint64_t)glyph << 32 | (uint64_t)(size * 8 + 0.5f) << 8 |
                   (uint64_t)step << 4 | (uint64_t)font << 1 | 1;
    int left, top, right, bottom;
    if (!room_for_glyph(out))
        return NULL;
    paint_glyph* found = &out->glyphs[glyph_slot(out->glyphs, out->glyph_capacity, key)];
    if (found->key == key)
        return found;
    float scale = stbtt_ScaleForMappingEmToPixels(&fonts[font], size);
    float move = (float)step / 4;
    stbtt_GetGlyphBitmapBoxSubpixel(&fonts[font], glyph, scale, scale, move, 0, &left, &top,
                                    &right, &bottom);
    int width = right - left, height = bottom - top;
    if (width >= PAINT_ATLAS_SIZE - 2 || height >= PAINT_ATLAS_SIZE - 2)
        return NULL;
    if (out->pen_x + width + 1 > PAINT_ATLAS_SIZE) {
        out->pen_x = 1;
        out->pen_y += out->shelf + 1;
        out->shelf = 0;
    }
    if (out->pen_y + height + 1 > PAINT_ATLAS_SIZE) {
        out->atlas_full = true;
        return NULL;
    }
    if (width > 0 && height > 0) {
        stbtt_MakeGlyphBitmapSubpixel(&fonts[font],
                                      out->atlas + out->pen_y * PAINT_ATLAS_SIZE + out->pen_x,
                                      width, height, PAINT_ATLAS_SIZE, scale, scale, move, 0,
                                      glyph);
        out->atlas_changed = true;
    }
    *found = (paint_glyph){key, (uint16_t)out->pen_x, (uint16_t)out->pen_y, (uint16_t)width,
                           (uint16_t)height, (float)left, (float)top};
    out->glyph_count++;
    out->pen_x += width + 1;
    if (height > out->shelf)
        out->shelf = height;
    return found;
}

/* Cuts the part of a glyph that is outside of its room. Returns false when nothing is left. */
static bool cut_glyph(paint_shape* shape, float from, float to) {
    float before = fmaxf(0, from - shape->a[0]);
    float after = fmaxf(0, shape->a[0] + shape->a[2] - to);
    shape->a[0] += before;
    shape->b[0] += before;
    shape->a[2] -= before + after;
    shape->b[2] -= before + after;
    return shape->a[2] > 0;
}

bool paint_words(paint* out, const paint_text* style, const char* text, size_t length,
                 uint32_t color) {
    int font = font_for(style->weight, style->mono), before = -1;
    int ascent, descent, gap;
    size_t at = 0;
    if (!open_fonts())
        return false;
    float size = style->size * out->scale;
    float scale = stbtt_ScaleForMappingEmToPixels(&fonts[font], size);
    stbtt_GetFontVMetrics(&fonts[font], &ascent, &descent, &gap);
    float middle = (style->y + style->height / 2) * out->scale;
    float base = floorf(middle + scale * (float)(ascent + descent) / 2 + 0.5f);
    float pen = (style->x - style->shift) * out->scale;
    float from = style->x * out->scale, to = (style->x + style->width) * out->scale;
    while (at < length) {
        int glyph = stbtt_FindGlyphIndex(&fonts[font], next_letter(text, length, &at));
        int advance, bearing;
        if (before >= 0)
            pen += scale * (float)stbtt_GetGlyphKernAdvance(&fonts[font], before, glyph);
        float whole = floorf(pen + 0.125f);
        int step = (int)((pen + 0.125f - whole) * 4);
        const paint_glyph* found = find_glyph(out, font, glyph, size, step);
        if (found == NULL)
            return !out->atlas_full;
        if (found->width > 0) {
            paint_shape* shape = add_shape(out);
            if (shape == NULL)
                return false;
            shape->a[0] = whole + found->left;
            shape->a[1] = base + found->top;
            shape->a[2] = shape->b[2] = found->width;
            shape->a[3] = shape->b[3] = found->height;
            shape->b[0] = found->x;
            shape->b[1] = found->y;
            shape->c[0] = PAINT_GLYPH;
            shape->c[1] = style->lean;
            shape->c[2] = middle;
            put_color(shape->color, color);
            if (style->clip && !cut_glyph(shape, from, to))
                out->count--;
        }
        stbtt_GetGlyphHMetrics(&fonts[font], glyph, &advance, &bearing);
        pen += scale * (float)advance + style->spacing * out->scale;
        before = glyph;
    }
    return true;
}
