/* The letters and the list of shapes of a window. It is the same for every system and for pages. */
#include "paint.h"

#if defined(FOUNDATION_FREESTANDING)
#include "page.h"
#else
#include <math.h>
#include <stdlib.h>
#include <string.h>
#endif

/* A page has the letters of one width in a file of their own, and brings them when a text needs them. */
#if !defined(FOUNDATION_FREESTANDING)
#include "../../sdl/native/vendor/dejavu_sans_mono.inc"
#endif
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
static bool fonts_ready, mono_ready;

static bool open_fonts(void) {
    if (!fonts_ready) {
        fonts_ready = stbtt_InitFont(&fonts[0], foundation_inter_regular_ttf, 0) &&
                      stbtt_InitFont(&fonts[1], foundation_inter_semibold_ttf, 0);
#if !defined(FOUNDATION_FREESTANDING)
        mono_ready = stbtt_InitFont(&fonts[2], foundation_dejavu_mono_ttf, 0) != 0;
#endif
    }
    return fonts_ready;
}

bool paint_font_mono(const uint8_t* file) {
    mono_ready = stbtt_InitFont(&fonts[2], file, 0) != 0;
    return mono_ready;
}

/* Until its file is there, a font of letters of one width has the height of the normal one. */
static const stbtt_fontinfo* face_of(int font) {
    return &fonts[font == 2 && !mono_ready ? 0 : font];
}

static bool font_has(int font, uint32_t letter) {
    return (font != 2 || mono_ready) && stbtt_FindGlyphIndex(&fonts[font], (int)letter) != 0;
}

int paint_font_for(int32_t weight, bool mono) {
    return mono ? 2 : weight >= 600 ? 1 : 0;
}

const uint8_t* paint_font_file(int font, size_t* size) {
#if !defined(FOUNDATION_FREESTANDING)
    if (font == 2) {
        *size = sizeof foundation_dejavu_mono_ttf;
        return foundation_dejavu_mono_ttf;
    }
#endif
    *size = font == 0 ? sizeof foundation_inter_regular_ttf : sizeof foundation_inter_semibold_ttf;
    return font == 0 ? foundation_inter_regular_ttf : foundation_inter_semibold_ttf;
}

uint32_t paint_letter(const char* text, size_t length, size_t* at) {
    const unsigned char* bytes = (const unsigned char*)text;
    unsigned char first = bytes[(*at)++];
    int more = first < 0x80 ? 0 : (first & 0xE0) == 0xC0 ? 1 : (first & 0xF0) == 0xE0 ? 2
               : (first & 0xF8) == 0xF0 ? 3 : -1;
    uint32_t letter = more == 0 ? first : more < 0 ? 0xFFFDu : first & (0x3Fu >> more);
    for (; more > 0; more--) {
        if (*at >= length || (bytes[*at] & 0xC0) != 0x80)
            return 0xFFFD;
        letter = letter << 6 | (bytes[(*at)++] & 0x3F);
    }
    return letter;
}

/* Pairs of the first and the last letter of a range. */
static bool in_ranges(const uint32_t* ranges, size_t count, uint32_t letter) {
    for (size_t i = 0; i < count; i += 2)
        if (letter >= ranges[i] && letter <= ranges[i + 1])
            return true;
    return false;
}

#define IN_RANGES(ranges, letter) in_ranges(ranges, sizeof ranges / sizeof *ranges, letter)

bool paint_joins(uint32_t letter, uint32_t before) {
    static const uint32_t marks[] = {0x0300,  0x036F,  0x1AB0,  0x1AFF,  0x1DC0,  0x1DFF,
                                     0x200C,  0x200D,  0x20D0,  0x20FF,  0xFE00,  0xFE0F,
                                     0xFE20,  0xFE2F,  0x1F3FB, 0x1F3FF, 0xE0020, 0xE01EF};
    return before == 0x200D || (letter >= 0x0300 && IN_RANGES(marks, letter));
}

/* The letters that are pictures with colors, by themselves or because the next one says so. */
bool paint_emoji(uint32_t letter, uint32_t next) {
    static const uint32_t pictures[] = {
        0x231A,  0x231B,  0x23E9,  0x23EC,  0x23F0,  0x23F0,  0x23F3,  0x23F3,  0x25FD,  0x25FE,
        0x2614,  0x2615,  0x2648,  0x2653,  0x267F,  0x267F,  0x2693,  0x2693,  0x26A1,  0x26A1,
        0x26AA,  0x26AB,  0x26BD,  0x26BE,  0x26C4,  0x26C5,  0x26CE,  0x26CE,  0x26D4,  0x26D4,
        0x26EA,  0x26EA,  0x26F2,  0x26F3,  0x26F5,  0x26F5,  0x26FA,  0x26FA,  0x26FD,  0x26FD,
        0x2705,  0x2705,  0x270A,  0x270B,  0x2728,  0x2728,  0x274C,  0x274C,  0x274E,  0x274E,
        0x2753,  0x2755,  0x2757,  0x2757,  0x2795,  0x2797,  0x27B0,  0x27B0,  0x27BF,  0x27BF,
        0x2B1B,  0x2B1C,  0x2B50,  0x2B50,  0x2B55,  0x2B55,  0x1F004, 0x1F004, 0x1F0CF, 0x1F0CF,
        0x1F18E, 0x1F18E, 0x1F191, 0x1F19A, 0x1F1E6, 0x1F1FF, 0x1F201, 0x1F201, 0x1F21A, 0x1F21A,
        0x1F22F, 0x1F22F, 0x1F232, 0x1F236, 0x1F238, 0x1F23A, 0x1F250, 0x1F251, 0x1F300, 0x1F320,
        0x1F32D, 0x1F335, 0x1F337, 0x1F37C, 0x1F37E, 0x1F393, 0x1F3A0, 0x1F3CA, 0x1F3CF, 0x1F3D3,
        0x1F3E0, 0x1F3F0, 0x1F3F4, 0x1F3F4, 0x1F3F8, 0x1F43E, 0x1F440, 0x1F440, 0x1F442, 0x1F4FC,
        0x1F4FF, 0x1F53D, 0x1F54B, 0x1F54E, 0x1F550, 0x1F567, 0x1F57A, 0x1F57A, 0x1F595, 0x1F596,
        0x1F5A4, 0x1F5A4, 0x1F5FB, 0x1F64F, 0x1F680, 0x1F6C5, 0x1F6CC, 0x1F6CC, 0x1F6D0, 0x1F6D2,
        0x1F6D5, 0x1F6DF, 0x1F6EB, 0x1F6EC, 0x1F6F4, 0x1F6FC, 0x1F7E0, 0x1F7EB, 0x1F7F0, 0x1F7F0,
        0x1F90C, 0x1F93A, 0x1F93C, 0x1F945, 0x1F947, 0x1F9FF, 0x1FA70, 0x1FAFF};
    if (next == 0xFE0F || next == 0x20E3 || (next >= 0x1F3FB && next <= 0x1F3FF))
        return true;
    return next != 0xFE0E && letter >= 0x231A && IN_RANGES(pictures, letter);
}

/* Letters that show nothing and take no room. */
static bool unseen(uint32_t letter) {
    static const uint32_t hidden[] = {0x0000, 0x001F, 0x007F, 0x009F, 0x00AD, 0x00AD,
                                      0x200B, 0x200B, 0x200E, 0x200F, 0x202A, 0x202E,
                                      0x2060, 0x206F, 0xFEFF, 0xFEFF};
    return (letter < 0x20 || letter >= 0x7F) && IN_RANGES(hidden, letter);
}

/* The sign that stands for another one in a text that goes to the left. */
static uint32_t mirrored(uint32_t letter) {
    static const uint16_t pairs[] = {'(', ')', '<', '>', '[', ']', '{', '}', 0xAB, 0xBB,
                                     0x2039, 0x203A, 0x2264, 0x2265};
    for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++)
        if (pairs[i] == letter)
            return pairs[i ^ 1];
    return letter;
}

/* Finds the next part of a text: letters that a font of the package writes one after the other, or
   letters that need more than that. Returns true for the second kind. */
static bool next_part(int font, const char* text, size_t length, size_t* at) {
    bool first = true, other = false;
    while (*at < length) {
        size_t next = *at;
        uint32_t letter = paint_letter(text, length, &next), before = letter;
        bool plain = unseen(letter) || font_has(font, letter);
        /* Everything that belongs to one letter stays with it. */
        while (next < length) {
            size_t after = next;
            const uint32_t mark = paint_letter(text, length, &after);
            if (before == letter && paint_emoji(letter, mark))
                plain = false;
            if (!paint_joins(mark, before))
                break;
            plain = false;
            before = mark;
            next = after;
        }
        if (next >= length && paint_emoji(letter, 0))
            plain = false;
        if (first)
            other = !plain;
        else if (other == plain)
            return other;
        first = false;
        *at = next;
    }
    return other;
}

static float plain_width(int font, const char* text, size_t from, size_t to, float scale,
                         float spacing, bool right_to_left) {
    const stbtt_fontinfo* face = face_of(font);
    float width = 0;
    int before = -1;
    while (from < to) {
        const uint32_t letter = paint_letter(text, to, &from);
        if (unseen(letter))
            continue;
        const int glyph =
            stbtt_FindGlyphIndex(face, (int)(right_to_left ? mirrored(letter) : letter));
        int advance, bearing;
        if (before >= 0)
            width += scale * (float)(right_to_left
                                         ? stbtt_GetGlyphKernAdvance(face, glyph, before)
                                         : stbtt_GetGlyphKernAdvance(face, before, glyph));
        stbtt_GetGlyphHMetrics(face, glyph, &advance, &bearing);
        width += scale * (float)advance + spacing;
        before = glyph;
    }
    return width;
}

static float pieces_width(const paint_piece* pieces, size_t count) {
    float width = 0;
    for (size_t i = 0; i < count; i++)
        width += pieces[i].advance;
    return width;
}

float paint_measure(const char* text, size_t length, float size, int32_t weight, bool mono,
                    float spacing) {
    const paint_font style = {size, spacing, weight, mono};
    const int font = paint_font_for(weight, mono);
    float width = 0;
    if (!open_fonts())
        return 0;
    const float scale = stbtt_ScaleForMappingEmToPixels(face_of(font), size);
    for (size_t at = 0; at < length;) {
        const size_t from = at;
        if (next_part(font, text, length, &at)) {
            const paint_piece* pieces;
            const size_t count = words_split(&style, text, length, from, at, false, &pieces);
            width += pieces_width(pieces, count);
        } else {
            width += plain_width(font, text, from, at, scale, spacing, false);
        }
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
    free(out->parts);
    memset(out, 0, sizeof *out);
}

void paint_begin(paint* out, float scale) {
    out->count = 0;
    out->part_count = 0;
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

bool paint_clip(paint* out, float x, float y, float width, float height) {
    if (out->part_count == out->part_capacity) {
        size_t capacity = out->part_capacity == 0 ? 8 : out->part_capacity * 2;
        paint_part* parts = realloc(out->parts, capacity * sizeof *parts);
        if (parts == NULL)
            return false;
        out->parts = parts;
        out->part_capacity = capacity;
    }
    paint_part* part = &out->parts[out->part_count++];
    *part = (paint_part){.first = (uint32_t)out->count, .width = -1};
    if (width < 0)
        return true;
    /* The nearest whole pixels, so that two areas beside each other do not cover the same ones. */
    const float left = x * out->scale, top = y * out->scale;
    part->x = left > 0 ? (int32_t)(left + 0.5f) : 0;
    part->y = top > 0 ? (int32_t)(top + 0.5f) : 0;
    const float right = (x + width) * out->scale, end = (y + height) * out->scale;
    part->width = right > 0 ? (int32_t)(right + 0.5f) - part->x : 0;
    part->height = end > 0 ? (int32_t)(end + 0.5f) - part->y : 0;
    if (part->width < 0 || part->height < 0)
        part->width = part->height = 0;
    return true;
}

uint32_t paint_part_size(const paint* out, size_t part) {
    const size_t end = part + 1 < out->part_count ? out->parts[part + 1].first : out->count;
    return (uint32_t)end - out->parts[part].first;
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

/* Takes an area of the atlas. Returns false when there is none, and then the caller begins again. */
static bool take_area(paint* out, int width, int height) {
    if (width >= PAINT_ATLAS_SIZE - 2 || height >= PAINT_ATLAS_SIZE - 2)
        return false;
    if (out->pen_x + width + 1 > PAINT_ATLAS_SIZE) {
        out->pen_x = 1;
        out->pen_y += out->shelf + 1;
        out->shelf = 0;
    }
    if (out->pen_y + height + 1 > PAINT_ATLAS_SIZE) {
        out->atlas_full = true;
        return false;
    }
    return true;
}

static void keep_glyph(paint* out, paint_glyph* found, uint64_t key, int width, int height,
                       int taken) {
    found->key = key;
    found->x = (uint16_t)out->pen_x;
    found->y = (uint16_t)out->pen_y;
    found->width = (uint16_t)width;
    found->height = (uint16_t)height;
    out->glyph_count++;
    out->pen_x += taken + 1;
    if (height > out->shelf)
        out->shelf = height;
    if (width > 0 && height > 0)
        out->atlas_changed = true;
}

/* Finds a letter of the package in the atlas, or draws it there. A letter has four places between two
   pixels. The names of these letters are odd numbers, and those of pieces are even ones. */
static const paint_glyph* find_glyph(paint* out, int font, int glyph, float size, int step) {
    uint64_t key = (uint64_t)glyph << 32 | (uint64_t)(size * 8 + 0.5f) << 8 |
                   (uint64_t)step << 4 | (uint64_t)font << 1 | 1;
    int left, top, right, bottom;
    if (!room_for_glyph(out))
        return NULL;
    paint_glyph* found = &out->glyphs[glyph_slot(out->glyphs, out->glyph_capacity, key)];
    if (found->key == key)
        return found;
    float scale = stbtt_ScaleForMappingEmToPixels(face_of(font), size);
    float move = (float)step / 4;
    stbtt_GetGlyphBitmapBoxSubpixel(&fonts[font], glyph, scale, scale, move, 0, &left, &top,
                                    &right, &bottom);
    int width = right - left, height = bottom - top;
    if (!take_area(out, width, height))
        return NULL;
    if (width > 0 && height > 0)
        stbtt_MakeGlyphBitmapSubpixel(&fonts[font],
                                      out->atlas + out->pen_y * PAINT_ATLAS_SIZE + out->pen_x,
                                      width, height, PAINT_ATLAS_SIZE, scale, scale, move, 0,
                                      glyph);
    found->left = (float)left;
    found->top = (float)top;
    found->colors = false;
    keep_glyph(out, found, key, width, height, width);
    return found;
}

/* The same for a piece. One with colors takes four areas side by side. */
static const paint_glyph* find_piece(paint* out, const paint_font* font, const char* text,
                                     const paint_piece* piece, int step) {
    const uint64_t key = (words_name(font, text, piece) << 3 | (uint64_t)step << 1) & ~UINT64_C(1);
    paint_picture picture;
    if (key == 0 || !room_for_glyph(out))
        return NULL;
    paint_glyph* found = &out->glyphs[glyph_slot(out->glyphs, out->glyph_capacity, key)];
    if (found->key == key)
        return found;
    if (!words_picture(font, text, piece, (float)step / 4, &picture))
        memset(&picture, 0, sizeof picture);
    const int planes = picture.colors ? 4 : 1, taken = (picture.width + 1) * planes - 1;
    if (!take_area(out, taken, picture.height))
        return NULL;
    for (int plane = 0; plane < planes; plane++)
        for (int y = 0; y < picture.height; y++) {
            const uint8_t* from = picture.bytes + (ptrdiff_t)y * picture.stride + plane;
            uint8_t* to = out->atlas + (out->pen_y + y) * PAINT_ATLAS_SIZE + out->pen_x +
                          plane * (picture.width + 1);
            for (int x = 0; x < picture.width; x++)
                to[x] = from[x * planes];
        }
    found->left = picture.left;
    found->top = picture.top;
    found->colors = picture.colors;
    keep_glyph(out, found, key, picture.width, picture.height, taken);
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

/* The place of a line of text while it is drawn, in the pixels of the target. */
typedef struct line {
    paint* out;
    const paint_text* style;
    const char* text;
    int font;
    float size, scale, middle, base, from, to, spacing;
    uint32_t color;
} line;

static bool add_glyph(const line* line, const paint_glyph* found, float x, float y) {
    if (found->width == 0 || found->height == 0)
        return true;
    paint_shape* shape = add_shape(line->out);
    if (shape == NULL)
        return false;
    shape->a[0] = x + found->left;
    shape->a[1] = y + found->top;
    shape->a[2] = shape->b[2] = found->width;
    shape->a[3] = shape->b[3] = found->height;
    shape->b[0] = found->x;
    shape->b[1] = found->y;
    shape->c[0] = found->colors ? PAINT_COLORS : PAINT_GLYPH;
    shape->c[1] = line->style->lean;
    shape->c[2] = line->middle;
    shape->c[3] = (float)(found->width + 1);
    put_color(shape->color, line->color);
    if (line->style->clip && !cut_glyph(shape, line->from, line->to))
        line->out->count--;
    return true;
}

/* Splits a place in a whole pixel and one of four steps. */
static int step_of(float pen, float* whole) {
    *whole = floorf(pen + 0.125f);
    return (int)((pen + 0.125f - *whole) * 4);
}

/* Draws letters of the package from a place on. To the left, the place is their right side. */
static bool draw_plain(const line* line, size_t at, size_t end, float pen) {
    const stbtt_fontinfo* face = face_of(line->font);
    const bool left = line->style->right_to_left;
    int before = -1;
    while (at < end) {
        const uint32_t letter = paint_letter(line->text, end, &at);
        if (unseen(letter))
            continue;
        const int glyph = stbtt_FindGlyphIndex(face, (int)(left ? mirrored(letter) : letter));
        int advance, bearing;
        float whole;
        stbtt_GetGlyphHMetrics(face, glyph, &advance, &bearing);
        const float wide = line->scale * (float)advance + line->spacing;
        if (before >= 0 && left)
            pen -= line->scale * (float)stbtt_GetGlyphKernAdvance(face, glyph, before);
        else if (before >= 0)
            pen += line->scale * (float)stbtt_GetGlyphKernAdvance(face, before, glyph);
        if (left)
            pen -= wide;
        const int step = step_of(pen, &whole);
        const paint_glyph* found = find_glyph(line->out, line->font, glyph, line->size, step);
        if (found == NULL)
            return !line->out->atlas_full;
        if (!add_glyph(line, found, whole, line->base))
            return false;
        if (!left)
            pen += wide;
        before = glyph;
    }
    return true;
}

static bool draw_pieces(const line* line, const paint_font* font, const paint_piece* pieces,
                        size_t count, float pen) {
    for (size_t i = 0; i < count; i++) {
        float whole;
        const int step = step_of(pen + pieces[i].x, &whole);
        const paint_glyph* found =
            find_piece(line->out, font, line->text, &pieces[i], pieces[i].emoji ? 0 : step);
        if (found == NULL && line->out->atlas_full)
            return false;
        if (found != NULL &&
            !add_glyph(line, found, whole, line->base + floorf(pieces[i].y + 0.5f)))
            return false;
        pen += pieces[i].advance;
    }
    return true;
}

bool paint_words(paint* out, const paint_text* style, const char* text, size_t length,
                 uint32_t color) {
    const int font = paint_font_for(style->weight, style->mono);
    int ascent, descent, gap;
    if (!open_fonts())
        return false;
    const float size = style->size * out->scale;
    const float scale = stbtt_ScaleForMappingEmToPixels(face_of(font), size);
    const paint_font own = {size, style->spacing * out->scale, style->weight, style->mono};
    stbtt_GetFontVMetrics(face_of(font), &ascent, &descent, &gap);
    const float middle = (style->y + style->height / 2) * out->scale;
    const line line = {
        .out = out,
        .style = style,
        .text = text,
        .font = font,
        .size = size,
        .scale = scale,
        .middle = middle,
        .base = floorf(middle + scale * (float)(ascent + descent) / 2 + 0.5f),
        .from = style->x * out->scale,
        .to = (style->x + style->width) * out->scale,
        .spacing = style->spacing * out->scale,
        .color = color,
    };
    const bool left = style->right_to_left;
    float pen = (style->x - style->shift) * out->scale;
    if (left)
        pen += paint_measure(text, length, size, style->weight, style->mono, line.spacing);
    for (size_t at = 0; at < length;) {
        const size_t from = at;
        const bool other = next_part(font, text, length, &at);
        const paint_piece* pieces = NULL;
        size_t count = 0;
        /* Letters in a row have their width only when something follows them. */
        float width = 0;
        if (other) {
            count = words_split(&own, text, length, from, at, left, &pieces);
            width = pieces_width(pieces, count);
        } else if (left || at < length) {
            width = plain_width(font, text, from, at, scale, line.spacing, left);
        }
        if (!(other ? draw_pieces(&line, &own, pieces, count, left ? pen - width : pen)
                    : draw_plain(&line, from, at, pen)))
            return false;
        pen += left ? -width : width;
    }
    return true;
}
