/* Writes the letters that the fonts of the package do not have, with the fonts of the system. */
#include <SDL3/SDL.h>

#include "fonts.h"
#include "letters.h"
#include "paint.h"

/* The first three fonts are those of the package. */
enum { OWN_FONTS = 3 };

typedef struct words_font {
    char* path;
    uint32_t index;
    int32_t weight;
    foundation_letters_font* font;
} words_font;

typedef struct words_letter {
    /* The letter and the wish for it, or 0 for a free place. */
    uint64_t key;
    uint32_t font;
} words_letter;

static words_font* fonts;
static uint32_t font_count;
static words_letter* known;
static size_t known_count, known_room;
static paint_piece* pieces;
static size_t piece_count, piece_room;
static foundation_letters_glyph* glyphs;
static size_t glyph_room;

static bool grow(void** list, size_t* room, size_t wanted, size_t size) {
    if (wanted <= *room)
        return true;
    size_t next = *room == 0 ? 64 : *room * 2;
    while (next < wanted)
        next *= 2;
    void* larger = SDL_realloc(*list, next * size);
    if (larger == NULL)
        return false;
    *list = larger;
    *room = next;
    return true;
}

/* The number of a font in the list, which it joins when it is new. */
static uint32_t font_number(const char* path, uint32_t index, int32_t weight) {
    static size_t room;
    for (uint32_t i = OWN_FONTS; i < font_count; i++)
        if (fonts[i].index == index && fonts[i].weight == weight &&
            SDL_strcmp(fonts[i].path, path) == 0)
            return i;
    if (font_count >= 4096 || !grow((void**)&fonts, &room, (size_t)font_count + 1, sizeof *fonts))
        return 0;
    words_font* added = &fonts[font_count];
    *added = (words_font){SDL_strdup(path), index, weight,
                          foundation_letters_open(path, index, weight)};
    if (added->path == NULL || added->font == NULL) {
        SDL_free(added->path);
        foundation_letters_close(added->font);
        return 0;
    }
    return font_count++;
}

static bool open_own(void) {
    static size_t room;
    if (font_count != 0)
        return true;
    if (!grow((void**)&fonts, &room, OWN_FONTS, sizeof *fonts))
        return false;
    for (int i = 0; i < OWN_FONTS; i++) {
        size_t size;
        const uint8_t* bytes = paint_font_file(i, &size);
        fonts[i] = (words_font){NULL, 0, 0, foundation_letters_open_bytes(bytes, size)};
        if (fonts[i].font == NULL)
            return false;
    }
    font_count = OWN_FONTS;
    return true;
}

/* The font for a letter, in a picture with colors or not. */
static uint32_t font_of(const paint_font* font, uint32_t letter, bool emoji) {
    const uint32_t own = (uint32_t)paint_font_for(font->weight, font->mono);
    if (!emoji && foundation_letters_has(fonts[own].font, letter))
        return own;
    const uint64_t key = (uint64_t)letter << 20 | (uint64_t)(font->weight & 0xFFFF) << 4 |
                         (uint64_t)font->mono << 2 | (uint64_t)emoji << 1 | 1;
    if ((known_count + 1) * 2 > known_room) {
        const size_t room = known_room == 0 ? 256 : known_room * 2;
        words_letter* larger = SDL_calloc(room, sizeof *larger);
        if (larger == NULL)
            return own;
        for (size_t i = 0; i < known_room; i++) {
            if (known[i].key == 0)
                continue;
            size_t at = (size_t)(known[i].key * UINT64_C(0x9E3779B97F4A7C15) >> 40) & (room - 1);
            while (larger[at].key != 0)
                at = (at + 1) & (room - 1);
            larger[at] = known[i];
        }
        SDL_free(known);
        known = larger;
        known_room = room;
    }
    size_t at = (size_t)(key * UINT64_C(0x9E3779B97F4A7C15) >> 40) & (known_room - 1);
    while (known[at].key != 0 && known[at].key != key)
        at = (at + 1) & (known_room - 1);
    if (known[at].key == key)
        return known[at].font;
    /* The fonts that are open already come first, so that a line has few of them. */
    uint32_t found = own;
    for (uint32_t i = OWN_FONTS; i < font_count && found == own; i++)
        if (fonts[i].weight == font->weight && foundation_letters_has(fonts[i].font, letter) &&
            foundation_letters_colors(fonts[i].font) == emoji)
            found = i;
    if (found == own) {
        const fonts_wish wish = {letter, font->weight, font->mono, emoji};
        char path[FONTS_PATH];
        uint32_t index = 0;
        if (fonts_find(&wish, path, &index)) {
            const uint32_t number = font_number(path, index, font->weight);
            found = number == 0 ? own : number;
        }
    }
    known[at] = (words_letter){key, found};
    known_count++;
    return found;
}

/* A text joined by hand, as in Arabic, has no room between its letters. */
static bool cursive(uint32_t letter) {
    return (letter >= 0x0600 && letter <= 0x08FF) || (letter >= 0xFB50 && letter <= 0xFEFC) ||
           (letter >= 0x1800 && letter <= 0x18AF) || (letter >= 0x10D00 && letter <= 0x10D3F);
}

/* Adds the letters of a part of a text that one font writes. */
static bool add_part(const paint_font* font, uint32_t number, bool emoji, const char* text,
                     size_t length, size_t from, size_t to, bool right_to_left) {
    foundation_letters_font* face = fonts[number].font;
    const char* language = fonts_language();
    size_t count = foundation_letters_shape(face, text, length, from, to, font->size, right_to_left,
                                            language, glyphs, glyph_room);
    if (count > glyph_room) {
        if (!grow((void**)&glyphs, &glyph_room, count, sizeof *glyphs))
            return false;
        count = foundation_letters_shape(face, text, length, from, to, font->size, right_to_left,
                                         language, glyphs, glyph_room);
    }
    if (!grow((void**)&pieces, &piece_room, piece_count + count, sizeof *pieces))
        return false;
    for (size_t i = 0; font->spacing != 0 && i < count; i++) {
        size_t start = glyphs[i].start;
        /* The room comes after a letter: on its right side, or on its left one. */
        const size_t beside = right_to_left ? i - 1 : i + 1;
        if ((beside < count && glyphs[beside].start == glyphs[i].start) ||
            cursive(paint_letter(text, length, &start)))
            continue;
        glyphs[i].advance += font->spacing;
        if (right_to_left)
            glyphs[i].x += font->spacing;
    }
    for (size_t i = 0; i < count; i++)
        pieces[piece_count++] = (paint_piece){
            .font = number,
            .glyph = glyphs[i].glyph,
            .start = glyphs[i].start,
            .end = glyphs[i].start,
            .emoji = emoji,
            .x = glyphs[i].x,
            .y = glyphs[i].y,
            .advance = glyphs[i].advance,
        };
    return true;
}

size_t words_split(const paint_font* font, const char* text, size_t length, size_t from, size_t to,
                   bool right_to_left, const paint_piece** out) {
    size_t start = from, at = from;
    uint32_t number = 0;
    bool emoji = false;
    piece_count = 0;
    *out = pieces;
    if (!open_own())
        return 0;
    while (at < to) {
        /* One letter with its marks. */
        size_t next = at, after;
        const uint32_t letter = paint_letter(text, to, &next);
        uint32_t before = letter, mark = 0, second = 0;
        for (after = next; after < to; next = after) {
            mark = paint_letter(text, to, &after);
            if (second == 0)
                second = mark;
            if (!paint_joins(mark, before) &&
                !(before >= 0x1F1E6 && before <= 0x1F1FF && mark >= 0x1F1E6 && mark <= 0x1F1FF &&
                  before == letter))
                break;
            before = mark;
        }
        const bool picture = paint_emoji(letter, second);
        uint32_t wanted = font_of(font, letter, picture);
        /* A font without the mark gives way to one that has both. */
        if (!picture && second >= 0x0300 && second < 0xFE00 && second != 0x200C &&
            second != 0x200D && !foundation_letters_has(fonts[wanted].font, second)) {
            const uint32_t other = font_of(font, second, false);
            if (foundation_letters_has(fonts[other].font, letter))
                wanted = other;
        }
        if (at != start && (wanted != number || picture != emoji)) {
            if (!add_part(font, number, emoji, text, length, start, at, right_to_left))
                return 0;
            start = at;
        }
        number = wanted;
        emoji = picture;
        at = next;
    }
    if (start < to && !add_part(font, number, emoji, text, length, start, to, right_to_left))
        return 0;
    *out = pieces;
    return piece_count;
}

uint64_t words_name(const paint_font* font, const char* text, const paint_piece* piece) {
    (void)text;
    return (uint64_t)piece->glyph << 28 | (uint64_t)piece->font << 16 |
           (uint64_t)((uint32_t)(font->size * 8 + 0.5f) & 0xFFFF);
}

/* The bytes of the last picture. */
static uint8_t* picture_bytes;
static size_t picture_room;

/* Makes a picture smaller. Every pixel is the mean of the area that it covers. */
static void shrink(const uint8_t* from, int stride, int width, int height, uint8_t* to, int wide,
                   int high) {
    for (int y = 0; y < high; y++)
        for (int x = 0; x < wide; x++) {
            const float left = (float)x * (float)width / (float)wide;
            const float right = (float)(x + 1) * (float)width / (float)wide;
            const float top = (float)y * (float)height / (float)high;
            const float bottom = (float)(y + 1) * (float)height / (float)high;
            float sum[4] = {0}, all = 0;
            for (int v = (int)top; v < height && (float)v < bottom; v++)
                for (int u = (int)left; u < width && (float)u < right; u++) {
                    const uint8_t* pixel = from + v * stride + u * 4;
                    const float part =
                        (SDL_min(right, (float)(u + 1)) - SDL_max(left, (float)u)) *
                        (SDL_min(bottom, (float)(v + 1)) - SDL_max(top, (float)v));
                    const float alpha = part * (float)pixel[3] / 255.0f;
                    for (int i = 0; i < 3; i++)
                        sum[i] += (float)pixel[i] * alpha;
                    sum[3] += (float)pixel[3] * part;
                    all += part;
                }
            for (int i = 0; i < 4; i++)
                to[(y * wide + x) * 4 + i] = (uint8_t)(all > 0 ? sum[i] / all + 0.5f : 0);
        }
}

static bool open_png(const foundation_letters_picture* drawn, paint_picture* picture) {
    SDL_Surface* read = SDL_LoadPNG_IO(SDL_IOFromConstMem(drawn->bytes, drawn->size), true);
    SDL_Surface* plain = read == NULL ? NULL : SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32);
    const size_t size = (size_t)drawn->width * (size_t)drawn->height * 4;
    const bool ready =
        plain != NULL && grow((void**)&picture_bytes, &picture_room, size, sizeof *picture_bytes);
    if (ready)
        shrink(plain->pixels, plain->pitch, plain->w, plain->h, picture_bytes, drawn->width,
               drawn->height);
    SDL_DestroySurface(plain);
    SDL_DestroySurface(read);
    picture->colors = true;
    return ready;
}

bool words_picture(const paint_font* font, const char* text, const paint_piece* piece, float move,
                   paint_picture* picture) {
    foundation_letters_picture drawn;
    (void)text;
    if (!foundation_letters_draw(fonts[piece->font].font, piece->glyph, font->size, move, &drawn))
        return false;
    *picture = (paint_picture){.width = drawn.width, .height = drawn.height, .left = drawn.left,
                               .top = SDL_floorf(drawn.top + 0.5f)};
    const int planes = drawn.kind == FOUNDATION_LETTERS_COLORS ? 4 : 1;
    const size_t size = (size_t)drawn.width * (size_t)drawn.height * (size_t)planes;
    bool ready = true;
    if (drawn.kind == FOUNDATION_LETTERS_PNG) {
        ready = open_png(&drawn, picture);
    } else {
        ready = size == 0 ||
                grow((void**)&picture_bytes, &picture_room, size, sizeof *picture_bytes);
        picture->colors = planes == 4;
        for (int y = 0; ready && y < drawn.height; y++) {
            const uint8_t* from = drawn.bytes + (ptrdiff_t)y * drawn.stride;
            uint8_t* to = picture_bytes + (size_t)y * (size_t)drawn.width * (size_t)planes;
            SDL_memcpy(to, from, (size_t)drawn.width * (size_t)planes);
            /* The colors come in the order blue, green, red. */
            for (int x = 0; planes == 4 && x < drawn.width; x++) {
                const uint8_t blue = to[x * 4];
                to[x * 4] = to[x * 4 + 2];
                to[x * 4 + 2] = blue;
            }
        }
    }
    foundation_letters_release(&drawn);
    picture->bytes = picture_bytes;
    picture->stride = picture->width * (picture->colors ? 4 : 1);
    return ready;
}
