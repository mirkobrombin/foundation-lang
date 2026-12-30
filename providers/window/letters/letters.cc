/* Finds and draws the letters of every script with HarfBuzz. Its functions stay in this file, so a
   program can use the shared HarfBuzz of its system too. */
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#define HB_EXTERN static
#define HB_LEAN 1
#define HB_CONFIG_OVERRIDE_H "config.h"
#define HB_HAS_RASTER 1
#define HAVE_RASTER 1
#define NDEBUG 1
#define HB_NO_PRAGMA_GCC_DIAGNOSTIC 1
#if !defined(_WIN32)
#define HAVE_MMAP 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_UNISTD_H 1
#endif
#include "harfbuzz-world.cc"

/* Templates of HarfBuzz name these functions of its subsetter, which is not a part of this file. A
   static function that something names needs a body, and nothing calls these. */
#define LETTERS_WITHOUT(name)                                                                    \
    static hb_##name##_t* hb_##name##_reference(hb_##name##_t* value) { return value; }          \
    static void hb_##name##_destroy(hb_##name##_t*) {}                                           \
    static hb_bool_t hb_##name##_set_user_data(hb_##name##_t*, hb_user_data_key_t*, void*,       \
                                               hb_destroy_func_t, hb_bool_t) {                   \
        return false;                                                                            \
    }                                                                                            \
    static void* hb_##name##_get_user_data(const hb_##name##_t*, hb_user_data_key_t*) {          \
        return nullptr;                                                                          \
    }
LETTERS_WITHOUT(subset_input)
LETTERS_WITHOUT(subset_plan)
#undef LETTERS_WITHOUT

#include "../native/letters.h"

struct foundation_letters_font {
    hb_font_t* font;
    hb_buffer_t* buffer;
    bool colors;
};

/* A length of HarfBuzz is a whole number, so a pixel has 64 parts. */
static const float parts = 64.0f;

static void set_size(hb_font_t* font, float size) {
    const int scale = (int)(size * parts + 0.5f);
    int x, y;
    hb_font_get_scale(font, &x, &y);
    if (x != scale || y != scale)
        hb_font_set_scale(font, scale, scale);
}

static foundation_letters_font* open_face(hb_face_t* face, int32_t weight) {
    if (face == NULL)
        return NULL;
    foundation_letters_font* self = (foundation_letters_font*)calloc(1, sizeof *self);
    hb_face_make_immutable(face);
    if (self != NULL) {
        self->font = hb_font_create(face);
        self->buffer = hb_buffer_create();
        self->colors = hb_ot_color_has_png(face) || hb_ot_color_has_paint(face) ||
                       hb_ot_color_has_layers(face);
        if (hb_ot_var_has_data(face)) {
            const hb_variation_t wanted = {HB_OT_TAG_VAR_AXIS_WEIGHT, (float)weight};
            hb_font_set_variations(self->font, &wanted, 1);
        } else if (weight >= 600 && !self->colors &&
                   hb_style_get_value(self->font, HB_STYLE_TAG_WEIGHT) < 600) {
            /* A font without heavy letters gets wider strokes, and the letters keep their places. */
            hb_font_set_synthetic_bold(self->font, 1 / 28.0f, 1 / 28.0f, true);
        }
    }
    hb_face_destroy(face);
    return self;
}

foundation_letters_font* foundation_letters_open(const char* path, uint32_t index,
                                                 int32_t weight) {
    return open_face(hb_face_create_from_file_or_fail(path, index), weight);
}

foundation_letters_font* foundation_letters_open_bytes(const uint8_t* bytes, size_t size) {
    hb_blob_t* blob = hb_blob_create_or_fail((const char*)bytes, (unsigned int)size,
                                             HB_MEMORY_MODE_READONLY, NULL, NULL);
    if (blob == NULL)
        return NULL;
    hb_face_t* face = hb_face_create_or_fail(blob, 0);
    hb_blob_destroy(blob);
    return open_face(face, 0);
}

void foundation_letters_close(foundation_letters_font* font) {
    if (font == NULL)
        return;
    hb_buffer_destroy(font->buffer);
    hb_font_destroy(font->font);
    free(font);
}

uint32_t foundation_letters_count(const char* path) {
    hb_blob_t* blob = hb_blob_create_from_file_or_fail(path);
    if (blob == NULL)
        return 0;
    const uint32_t count = hb_face_count(blob);
    hb_blob_destroy(blob);
    return count;
}

uint32_t foundation_letters_find(const char* path, const char* name) {
    const uint32_t count = foundation_letters_count(path);
    for (uint32_t index = 0; index < count; index++) {
        char found[256];
        unsigned int size = sizeof found;
        hb_face_t* face = hb_face_create_from_file_or_fail(path, index);
        if (face == NULL)
            continue;
        hb_ot_name_get_utf8(face, HB_OT_NAME_ID_POSTSCRIPT_NAME, HB_LANGUAGE_INVALID, &size, found);
        hb_face_destroy(face);
        if (strcmp(found, name) == 0)
            return index;
    }
    return 0;
}

bool foundation_letters_colors(const foundation_letters_font* font) {
    return font->colors;
}

bool foundation_letters_has(const foundation_letters_font* font, uint32_t letter) {
    hb_codepoint_t glyph;
    return hb_font_get_nominal_glyph(font->font, letter, &glyph);
}

static bool with_letters(hb_buffer_t* buffer) {
    unsigned int count;
    const hb_glyph_info_t* codes = hb_buffer_get_glyph_infos(buffer, &count);
    hb_unicode_funcs_t* unicode = hb_unicode_funcs_get_default();
    for (unsigned int index = 0; index < count; index += 1) {
        const hb_unicode_general_category_t category =
            hb_unicode_general_category(unicode, codes[index].codepoint);
        if (category >= HB_UNICODE_GENERAL_CATEGORY_LOWERCASE_LETTER &&
            category <= HB_UNICODE_GENERAL_CATEGORY_UPPERCASE_LETTER)
            return true;
    }
    return false;
}

/* Shapes letters of one script. */
static size_t shape_script(foundation_letters_font* font, const char* text, size_t length,
                           size_t from, size_t to, bool right_to_left, const char* language,
                           foundation_letters_glyph* glyphs, size_t room) {
    unsigned int count;
    hb_buffer_reset(font->buffer);
    hb_buffer_set_cluster_level(font->buffer, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
    hb_buffer_add_utf8(font->buffer, text, (int)length, (unsigned int)from, (int)(to - from));
    hb_buffer_set_direction(font->buffer, right_to_left ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    if (language != NULL)
        hb_buffer_set_language(font->buffer, hb_language_from_string(language, -1));
    hb_buffer_guess_segment_properties(font->buffer);
    /* A script like Arabic joins its letters from the right, also in a text that is only measured.
       Its numbers go from the left. */
    if (hb_script_get_horizontal_direction(hb_buffer_get_script(font->buffer)) == HB_DIRECTION_RTL &&
        with_letters(font->buffer))
        hb_buffer_set_direction(font->buffer, HB_DIRECTION_RTL);
    hb_shape(font->font, font->buffer, NULL, 0);
    const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(font->buffer, &count);
    const hb_glyph_position_t* places = hb_buffer_get_glyph_positions(font->buffer, &count);
    for (size_t i = 0; i < count && i < room; i++)
        glyphs[i] = foundation_letters_glyph{
            infos[i].codepoint, infos[i].cluster, (float)places[i].x_offset / parts,
            -(float)places[i].y_offset / parts, (float)places[i].x_advance / parts};
    return count;
}

/* The script of the letters from a byte on, and where they end. A sign that every script uses goes
   with the letters before it. */
static size_t script_end(const char* text, size_t from, size_t to) {
    hb_unicode_funcs_t* unicode = hb_unicode_funcs_get_default();
    hb_script_t script = HB_SCRIPT_COMMON;
    const uint8_t* at = (const uint8_t*)text + from;
    const uint8_t* end = (const uint8_t*)text + to;
    while (at < end) {
        hb_codepoint_t letter;
        const uint8_t* next = hb_utf8_t::next(at, end, &letter, 0xFFFD);
        const hb_script_t found = hb_unicode_script(unicode, letter);
        if (found != HB_SCRIPT_COMMON && found != HB_SCRIPT_INHERITED) {
            if (script != HB_SCRIPT_COMMON && script != found)
                break;
            script = found;
        }
        at = next;
    }
    return (size_t)(at - (const uint8_t*)text);
}

size_t foundation_letters_shape(foundation_letters_font* font, const char* text, size_t length,
                                size_t from, size_t to, float size, bool right_to_left,
                                const char* language, foundation_letters_glyph* glyphs,
                                size_t room) {
    size_t count = 0;
    set_size(font->font, size);
    while (from < to) {
        const size_t end = script_end(text, from, to);
        foundation_letters_glyph* place = count < room ? glyphs + count : NULL;
        const size_t left = count < room ? room - count : 0;
        const size_t added = shape_script(font, text, length, from, end, right_to_left, language,
                                          place, left);
        /* To the left, the later letters are before the others. */
        if (right_to_left && added <= left)
            std::rotate(glyphs, place, place + added);
        count += added;
        from = end;
    }
    return count;
}

static bool take_image(hb_raster_image_t* image, enum foundation_letters_kind kind,
                       foundation_letters_picture* picture) {
    hb_raster_extents_t place;
    if (image == NULL)
        return false;
    hb_raster_image_get_extents(image, &place);
    /* The rows of HarfBuzz go up, and those of a picture go down. */
    picture->kind = kind;
    picture->stride = -(int32_t)place.stride;
    picture->bytes = hb_raster_image_get_buffer(image);
    if (place.height > 0)
        picture->bytes += (size_t)place.stride * (place.height - 1);
    picture->width = (int32_t)place.width;
    picture->height = (int32_t)place.height;
    picture->left = (float)place.x_origin;
    picture->top = -(float)(place.y_origin + (int)place.height);
    picture->owner = image;
    return true;
}

bool foundation_letters_draw(foundation_letters_font* font, uint32_t glyph, float size, float move,
                             foundation_letters_picture* picture) {
    hb_face_t* face = hb_font_get_face(font->font);
    hb_glyph_extents_t area;
    memset(picture, 0, sizeof *picture);
    set_size(font->font, size);
    if (hb_ot_color_has_png(face)) {
        hb_blob_t* png = hb_ot_color_glyph_reference_png(font->font, glyph);
        unsigned int length = 0;
        const char* bytes = hb_blob_get_data(png, &length);
        if (length != 0 && hb_font_get_glyph_extents(font->font, glyph, &area)) {
            picture->kind = FOUNDATION_LETTERS_PNG;
            picture->bytes = (const uint8_t*)bytes;
            picture->size = length;
            picture->left = (float)area.x_bearing / parts;
            picture->top = -(float)area.y_bearing / parts;
            picture->width = (int32_t)ceilf((float)area.width / parts);
            picture->height = (int32_t)ceilf((float)-area.height / parts);
            picture->owner = png;
            return true;
        }
        hb_blob_destroy(png);
    }
    if (hb_ot_color_glyph_has_paint(face, glyph) ||
        hb_ot_color_glyph_get_layers(face, glyph, 0, NULL, NULL) != 0) {
        hb_raster_paint_t* paint = hb_raster_paint_create_or_fail();
        if (paint == NULL)
            return false;
        hb_raster_paint_set_scale_factor(paint, parts, parts);
        hb_raster_paint_set_transform(paint, 1, 0, 0, 1, move * parts, 0);
        hb_raster_image_t* image = NULL;
        if (hb_raster_paint_glyph_or_fail(paint, font->font, glyph))
            image = hb_raster_paint_render(paint);
        hb_raster_paint_destroy(paint);
        if (take_image(image, FOUNDATION_LETTERS_COLORS, picture))
            return true;
    }
    hb_raster_draw_t* draw = hb_raster_draw_create_or_fail();
    if (draw == NULL)
        return false;
    hb_raster_draw_set_scale_factor(draw, parts, parts);
    hb_raster_draw_set_transform(draw, 1, 0, 0, 1, move * parts, 0);
    hb_raster_draw_glyph(draw, font->font, glyph);
    hb_raster_image_t* image = hb_raster_draw_render(draw);
    hb_raster_draw_destroy(draw);
    return take_image(image, FOUNDATION_LETTERS_MASK, picture);
}

void foundation_letters_release(foundation_letters_picture* picture) {
    if (picture->owner == NULL)
        return;
    if (picture->kind == FOUNDATION_LETTERS_PNG)
        hb_blob_destroy((hb_blob_t*)picture->owner);
    else
        hb_raster_image_destroy((hb_raster_image_t*)picture->owner);
    picture->owner = NULL;
}
