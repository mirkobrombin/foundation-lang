/* A window of Foundation UI on the canvas of a web page. The page calls the exported functions, and
   reads the shapes and the letters from the memory of the program. */
#include "foundation/freestanding.h"

#include "page.h"
#include "paint.h"

#define EXPORT(name) __attribute__((export_name(name), used))
#define IMPORT(name) __attribute__((import_module("page"), import_name(name)))

static fdn_context context = FDN_CONTEXT_INIT;
static struct block {
    struct block* next;
    size_t kind;
}* spare[32];
extern unsigned char __heap_base;
static size_t top;

/* A block holds a power of two, and goes back to the blocks of its size. */
void* fdn_hook_alloc(size_t size) {
    size_t kind = 5;
    while (kind < 31 && ((size_t)1 << kind) < size + 16)
        kind++;
    if (kind > 30)
        return NULL;
    struct block* found = spare[kind];
    if (found != NULL) {
        spare[kind] = found->next;
    } else {
        if (top == 0)
            top = ((size_t)&__heap_base + 15) & ~(size_t)15;
        size_t end = top + ((size_t)1 << kind), room = __builtin_wasm_memory_size(0) * 65536;
        if (end < top || (end > room && __builtin_wasm_memory_grow(
                                            0, (end - room + 65535) / 65536) == (size_t)-1))
            return NULL;
        found = (struct block*)top;
        top = end;
    }
    found->kind = kind;
    return (char*)found + 16;
}

void fdn_hook_free(void* value) {
    struct block* found = (struct block*)((char*)value - 16);
    found->next = spare[found->kind];
    spare[found->kind] = found;
}

fdn_context* fdn_hook_context(void) {
    return &context;
}

/* The words of a panic stay in memory, for the page to show them. */
static const char* failure;
static size_t failure_size;

_Noreturn void fdn_hook_panic(fdn_string message, const fdn_panic_location* location) {
    (void)location;
    failure = message.data;
    failure_size = message.length;
    __builtin_trap();
}

void fdn_hook_write(const char* data, size_t length) {
    (void)data;
    (void)length;
}

void* malloc(size_t size) {
    return fdn_hook_alloc(size);
}

void free(void* value) {
    if (value != NULL)
        fdn_hook_free(value);
}

void* calloc(size_t count, size_t size) {
    void* value = malloc(count * size);
    return value == NULL ? NULL : memset(value, 0, count * size);
}

void* realloc(void* value, size_t size) {
    if (value == NULL)
        return malloc(size);
    size_t room = ((size_t)1 << ((struct block*)((char*)value - 16))->kind) - 16;
    if (size <= room)
        return value;
    void* larger = malloc(size);
    if (larger == NULL)
        return NULL;
    memcpy(larger, value, room);
    free(value);
    return larger;
}

double page_modulo(double value, double by) {
    return value - __builtin_trunc(value / by) * by;
}

/* The compiler calls these too. */
__attribute__((used)) void* memcpy(void* restrict to, const void* restrict from, size_t size) {
    unsigned char* a = to;
    const unsigned char* b = from;
    for (; size >= 8; size -= 8, a += 8, b += 8) {
        typedef unsigned long long __attribute__((aligned(1), may_alias)) word;
        *(word*)a = *(const word*)b;
    }
    while (size-- > 0) {
        __asm__ volatile("");
        *a++ = *b++;
    }
    return to;
}

__attribute__((used)) void* memmove(void* to, const void* from, size_t size) {
    unsigned char* a = to;
    const unsigned char* b = from;
    if (a <= b || a >= b + size)
        return memcpy(to, from, size);
    while (size-- > 0) {
        __asm__ volatile("");
        a[size] = b[size];
    }
    return to;
}

__attribute__((used)) void* memset(void* to, int value, size_t size) {
    unsigned char* a = to;
    while (size-- > 0) {
        __asm__ volatile("");
        *a++ = (unsigned char)value;
    }
    return to;
}

__attribute__((used)) int memcmp(const void* left, const void* right, size_t size) {
    const unsigned char *a = left, *b = right;
    for (size_t i = 0; i < size; i++)
        if (a[i] != b[i])
            return a[i] - b[i];
    return 0;
}

/* A product of 64 bits that is checked needs all of its 128 bits. */
__attribute__((used)) __int128 __multi3(__int128 left, __int128 right) {
    typedef unsigned long long word;
    const word a = (word)left, b = (word)right, low = 0xFFFFFFFFu;
    const word first = (a & low) * (b & low);
    const word second = (a >> 32) * (b & low) + (first >> 32);
    const word third = (a & low) * (b >> 32) + (second & low);
    const word high = (a >> 32) * (b >> 32) + (second >> 32) + (third >> 32) +
                      a * (word)((unsigned __int128)right >> 64) +
                      (word)((unsigned __int128)left >> 64) * b;
    return (__int128)((unsigned __int128)high << 64 | (third << 32 | (first & low)));
}

size_t strlen(const char* text) {
    size_t size = 0;
    while (text[size] != 0) {
        __asm__ volatile("");
        size++;
    }
    return size;
}

/* The browser writes what the fonts of the package cannot. The page measures a text, and draws it in
   memory that it asks for with room: one byte for each pixel, or four with colors. */
typedef struct page_drawing {
    float width, height, left, top, colors;
} page_drawing;

IMPORT("measure") float browser_measure(const char* text, size_t length, float size,
                                        int32_t weight, bool mono);
IMPORT("draw") const uint8_t* browser_draw(const char* text, size_t length, float size,
                                           int32_t weight, bool mono, bool right_to_left,
                                           float move, page_drawing* drawing);

static uint8_t* picture_bytes;
static size_t picture_room;

/* The page writes a picture here. The bytes before are gone. */
EXPORT("room") uint8_t* page_room(size_t size) {
    if (size > picture_room) {
        free(picture_bytes);
        picture_bytes = malloc(size);
        picture_room = picture_bytes == NULL ? 0 : size;
    }
    return picture_bytes;
}

EXPORT("font") const uint8_t* page_font(int32_t font) {
    size_t size;
    return paint_font_file(font, &size);
}

EXPORT("fontSize") size_t page_font_size(int32_t font) {
    size_t size;
    return paint_font_file(font, &size) == NULL ? 0 : size;
}

/* The page writes the file of the font with letters of one width here, and says when it is there. */
static uint8_t* mono_file;

EXPORT("monoRoom") uint8_t* page_mono_room(size_t size) {
    if (mono_file == NULL)
        mono_file = malloc(size);
    return mono_file;
}

EXPORT("mono") bool page_mono(void) {
    return paint_font_mono(mono_file);
}

static paint_piece* pieces;
static size_t piece_count, piece_room;

/* A word can be wider than the memory of the letters, so it has more than one part. */
enum { PART_WIDTH = 512 };

static bool add_piece(const paint_font* font, const char* text, size_t start, size_t end,
                      bool right_to_left, bool emoji, float spacing) {
    size_t at = start;
    const uint32_t first = paint_letter(text, end, &at);
    const bool blank = first == ' ' || first == 0xA0 || first == 0x3000;
    const float width =
        browser_measure(text + start, end - start, font->size, font->weight, font->mono);
    const size_t parts = blank ? 1 : (size_t)(width / PART_WIDTH) + 1;
    if (piece_count + parts > piece_room) {
        const size_t more = (piece_count + parts) * 2 + 32;
        paint_piece* larger = realloc(pieces, more * sizeof *pieces);
        if (larger == NULL)
            return false;
        pieces = larger;
        piece_room = more;
    }
    for (size_t part = 0; part < parts; part++)
        pieces[piece_count++] = (paint_piece){
            .font = blank ? 0 : right_to_left ? 2 : 1,
            .glyph = (uint32_t)part,
            .start = (uint32_t)start,
            .end = (uint32_t)end,
            .emoji = emoji,
            .x = (float)(part * PART_WIDTH),
            .advance = part + 1 == parts ? width + spacing : 0,
        };
    return true;
}

/* Scripts whose letters have another form next to each other. A word of them stays whole, and a
   cursive one takes no room between its letters. */
static bool cursive(uint32_t letter) {
    return (letter >= 0x0600 && letter <= 0x08FF) || (letter >= 0x1800 && letter <= 0x18AF) ||
           (letter >= 0xFB50 && letter <= 0xFDFF) || (letter >= 0xFE70 && letter <= 0xFEFE) ||
           (letter >= 0x10D00 && letter <= 0x10F6F) || (letter >= 0x1E900 && letter <= 0x1E95F);
}

static bool connected(uint32_t letter) {
    return cursive(letter) || (letter >= 0x0300 && letter <= 0x0DFF) ||
           (letter >= 0x0F00 && letter <= 0x10FF) || (letter >= 0x1200 && letter <= 0x1CFF) ||
           (letter >= 0xA800 && letter <= 0xABFF) || (letter >= 0x10000 && letter <= 0x16FFF);
}

/* Marks of scripts whose letters stand alone: Thai, Lao, Japanese and Korean. */
static bool marks(uint32_t letter) {
    static const uint32_t ranges[] = {0x0E31, 0x0E31, 0x0E33, 0x0E3A, 0x0E47, 0x0E4E,
                                      0x0EB1, 0x0EB1, 0x0EB3, 0x0EBC, 0x0EC8, 0x0ECE,
                                      0x1160, 0x11FF, 0x302A, 0x302F, 0x3099, 0x309A};
    for (size_t i = 0; i < sizeof ranges / sizeof *ranges; i += 2)
        if (letter >= ranges[i] && letter <= ranges[i + 1])
            return true;
    return false;
}

/* The browser writes from the left to the right in its own order, so the pieces turn around. */
static void turn_pieces(void) {
    for (size_t i = 0, j = piece_count; i + 1 < j; i++) {
        j--;
        const paint_piece one = pieces[i];
        pieces[i] = pieces[j];
        pieces[j] = one;
    }
    /* The parts of one word keep their order. */
    for (size_t i = 0, end; i < piece_count; i = end) {
        for (end = i + 1; end < piece_count && pieces[end].start == pieces[i].start; end++) {
        }
        for (size_t low = i, high = end; low + 1 < high; low++) {
            high--;
            const paint_piece one = pieces[low];
            pieces[low] = pieces[high];
            pieces[high] = one;
        }
    }
}

size_t words_split(const paint_font* font, const char* text, size_t length, size_t from, size_t to,
                   bool right_to_left, const paint_piece** out) {
    (void)length;
    piece_count = 0;
    while (from < to) {
        size_t at = from, count = 0;
        const uint32_t letter = paint_letter(text, to, &at);
        const bool whole = cursive(letter) || (connected(letter) && font->spacing == 0);
        uint32_t before = letter, next = 0;
        const size_t second = at;
        bool pair = false;
        count = 1;
        while (at < to) {
            size_t after = at;
            next = paint_letter(text, to, &after);
            const bool flag = !pair && before == letter && letter >= 0x1F1E6 &&
                              letter <= 0x1F1FF && next >= 0x1F1E6 && next <= 0x1F1FF;
            const bool joins = paint_joins(next, before) || marks(next) || flag;
            pair = pair || flag;
            if (!joins && !(whole && next != ' ' && connected(next)))
                break;
            if (!joins)
                count++;
            before = next;
            at = after;
        }
        size_t after = second;
        next = second < to ? paint_letter(text, to, &after) : 0;
        const float spacing = cursive(letter) ? 0 : font->spacing * (float)count;
        if (!add_piece(font, text, from, at, right_to_left, paint_emoji(letter, next), spacing))
            break;
        from = at;
    }
    if (right_to_left)
        turn_pieces();
    *out = pieces;
    return piece_count;
}

uint64_t words_name(const paint_font* font, const char* text, const paint_piece* piece) {
    uint64_t name = UINT64_C(0xCBF29CE484222325);
    const uint32_t more[] = {piece->font, piece->glyph, (uint32_t)(font->size * 8 + 0.5f),
                             (uint32_t)font->weight, font->mono};
    for (size_t i = piece->start; piece->font != 0 && i < piece->end; i++)
        name = (name ^ (unsigned char)text[i]) * UINT64_C(0x100000001B3);
    for (size_t i = 0; i < sizeof more / sizeof *more; i++)
        name = (name ^ more[i]) * UINT64_C(0x100000001B3);
    return name;
}

bool words_picture(const paint_font* font, const char* text, const paint_piece* piece, float move,
                   paint_picture* picture) {
    page_drawing drawn = {0};
    if (piece->font == 0)
        return false;
    const uint8_t* bytes =
        browser_draw(text + piece->start, piece->end - piece->start, font->size, font->weight,
                     font->mono, piece->font == 2, move, &drawn);
    const int planes = drawn.colors != 0 ? 4 : 1, from = (int)piece->glyph * PART_WIDTH;
    const int width = (int)drawn.width, left = (int)drawn.left;
    /* The first part has what is left of the pen, and the last one what is right of the word. */
    size_t parts = 1;
    for (const paint_piece* one = piece + 1;
         one < pieces + piece_count && one->start == piece->start; one++)
        parts++;
    const int start = piece->glyph == 0 ? 0 : from - left;
    const int end = parts == 1 ? width : from + PART_WIDTH - left;
    if (bytes == NULL || start >= width || end <= start)
        return false;
    *picture = (paint_picture){
        .bytes = bytes + (ptrdiff_t)start * planes,
        .colors = planes == 4,
        .width = (end < width ? end : width) - start,
        .height = (int)drawn.height,
        .stride = width * planes,
        .left = (float)(start + left - from),
        .top = drawn.top,
    };
    return true;
}

/* One component for the elements that the page keeps for a screen reader. The texts are in the
   memory that spoken gives, at name and at value. */
typedef struct page_reading {
    int32_t element, parent, reads;
    uint32_t flags;
    float x, y, width, height;
    int32_t low, high, now, at, of;
    uint32_t name, name_size, value, value_size, help, help_size;
} page_reading;

static struct {
    paint paint;
    int32_t width, height, pause;
    float scale;
    bool dark, still, ready;
    uint32_t color, drawings;
    double clock;
    void (*answer)(int32_t kind, float x, float y, void* data);
    void* data;
    char* text;
    size_t text_size, text_room;
    /* The field that somebody writes in. */
    bool writes, lines, used;
    float caret_x, caret_y, caret_height;
    char* value;
    size_t value_size, value_room, caret, anchor;
    int32_t cursor, field;
    /* The components as a screen reader knows them, with their texts one after the other. */
    page_reading* readings;
    size_t reading_count, reading_room;
    char* spoken;
    size_t spoken_size, spoken_room;
} page;

static bool grow(char** bytes, size_t* room, size_t size) {
    if (size <= *room)
        return true;
    char* larger = malloc(size);
    if (larger == NULL)
        return false;
    free(*bytes);
    *bytes = larger;
    *room = size;
    return true;
}

bool foundation_window_dark(void) {
    return page.dark;
}

bool foundation_window_still(void) {
    return page.still;
}

uint64_t foundation_window_clock(void) {
    return (uint64_t)page.clock;
}

void foundation_window_size(uint64_t handle, int32_t* width, int32_t* height) {
    (void)handle;
    *width = page.width;
    *height = page.height;
}

fdn_string foundation_window_words(uint64_t handle) {
    (void)handle;
    if (page.text_size == 0)
        return fdn_string_static("", 0);
    char* copy = fdn_alloc(page.text_size);
    memcpy(copy, page.text, page.text_size);
    return (fdn_string){copy, page.text_size, 1};
}

float foundation_window_measure(const fdn_string* text, float size, int32_t weight, bool mono,
                                float spacing) {
    return paint_measure(text->data, text->length, size, weight, mono, spacing);
}

void foundation_window_begin(uint64_t handle, float scale) {
    (void)handle;
    (void)scale;
    paint_begin(&page.paint, page.scale);
}

void foundation_window_box(uint64_t handle, float x, float y, float width, float height,
                           float radius, float round, float cut, float lean, float sheen_x,
                           float sheen_y, float sheen_at, float light_x, float light_y,
                           float light, float ring, uint32_t color, uint32_t fold,
                           uint32_t sheen) {
    const float place[15] = {x,       y,        width,   height,  radius, round, cut, lean,
                             sheen_x, sheen_y, sheen_at, light_x, light_y, light, ring};
    (void)handle;
    paint_box(&page.paint, place, color, fold, sheen);
}

void foundation_window_clip(uint64_t handle, float x, float y, float width, float height) {
    (void)handle;
    paint_clip(&page.paint, x, y, width, height);
}

void foundation_window_quad(uint64_t handle, float x1, float y1, float x2, float y2, float x3,
                            float y3, float x4, float y4, uint32_t color) {
    const float corners[8] = {x1, y1, x2, y2, x3, y3, x4, y4};
    (void)handle;
    paint_quad(&page.paint, corners, color);
}

void foundation_window_text(uint64_t handle, const fdn_string* text, float x, float y, float width,
                            float height, float size, int32_t weight, bool mono, float spacing,
                            float lean, float shift, bool clip, bool left, uint32_t color) {
    const paint_text style = {.x = x, .y = y, .width = width, .height = height, .size = size,
                              .spacing = spacing, .lean = lean, .shift = shift, .weight = weight,
                              .mono = mono, .clip = clip, .right_to_left = left};
    (void)handle;
    paint_words(&page.paint, &style, text->data, text->length, color);
}

int32_t foundation_window_show(uint64_t handle, uint32_t color, bool last) {
    (void)handle;
    if (page.paint.atlas_full && !last)
        return 1;
    page.color = color;
    page.drawings++;
    return 0;
}

void foundation_window_write(uint64_t handle, bool writes, bool lines, float x, float y,
                             float height) {
    (void)handle;
    page.writes = writes;
    page.lines = lines;
    page.caret_x = x;
    page.caret_y = y;
    page.caret_height = height;
}

void foundation_window_cursor(uint64_t handle, int32_t cursor) {
    (void)handle;
    page.cursor = cursor;
}

/* The text of the field with its selection, which the page keeps in a field of its own. */
void foundation_window_value(const fdn_string* value, uint64_t caret, uint64_t anchor) {
    page.value_size = 0;
    if (!grow(&page.value, &page.value_room, value->length))
        return;
    memcpy(page.value, value->data, value->length);
    page.value_size = value->length;
    page.caret = (size_t)caret;
    page.anchor = (size_t)anchor;
}

/* Whether the program took the last key, so that the page does nothing with it. */
void foundation_window_used(bool used) {
    page.used = used;
}

/* A page cannot know whether somebody uses a screen reader. */
bool foundation_window_listens(uint64_t handle) {
    (void)handle;
    return true;
}

void foundation_window_read(uint64_t handle) {
    (void)handle;
    page.reading_count = 0;
    page.spoken_size = 0;
}

/* Keeps a text, and returns its place. */
static uint32_t speak(const fdn_string* text) {
    const size_t at = page.spoken_size, size = at + text->length;
    if (size > page.spoken_room) {
        char* larger = realloc(page.spoken, size * 2);
        if (larger == NULL)
            return 0;
        page.spoken = larger;
        page.spoken_room = size * 2;
    }
    memcpy(page.spoken + at, text->data, text->length);
    page.spoken_size = size;
    return (uint32_t)at;
}

void foundation_window_read_one(uint64_t handle, int32_t element, int32_t parent, int32_t reads,
                                uint32_t flags, const fdn_string* name, const fdn_string* value,
                                float x, float y, float width, float height, int32_t low,
                                int32_t high, int32_t now, int32_t at, int32_t of) {
    (void)handle;
    if (page.reading_count == page.reading_room) {
        const size_t more = page.reading_room * 2 + 32;
        page_reading* larger = realloc(page.readings, more * sizeof *larger);
        if (larger == NULL)
            return;
        page.readings = larger;
        page.reading_room = more;
    }
    page.readings[page.reading_count++] = (page_reading){
        .element = element,
        .parent = parent,
        .reads = reads,
        .flags = flags,
        .x = x,
        .y = y,
        .width = width,
        .height = height,
        .low = low,
        .high = high,
        .now = now,
        .at = at,
        .of = of,
        .name = speak(name),
        .name_size = (uint32_t)name->length,
        .value = speak(value),
        .value_size = (uint32_t)value->length,
    };
}

void foundation_window_read_help(uint64_t handle, const fdn_string* help) {
    (void)handle;
    if (page.reading_count == 0)
        return;
    page_reading* last = &page.readings[page.reading_count - 1];
    last->help = speak(help);
    last->help_size = (uint32_t)help->length;
}

/* The field of the page finds its words and its lines by itself. */
void foundation_window_read_break(uint64_t handle, int32_t unit, uint64_t end) {
    (void)handle;
    (void)unit;
    (void)end;
}

void foundation_window_read_end(uint64_t handle, int32_t field, uint64_t caret, uint64_t anchor) {
    (void)handle;
    (void)caret;
    (void)anchor;
    page.field = field;
}

void foundation_window_pause(int32_t milliseconds) {
    page.pause = milliseconds;
}

void foundation_window_keep(void (*answer)(int32_t, float, float, void*), void* data) {
    page.answer = answer;
    page.data = data;
}

/* The program: its package declares this function and calls window.Page in it. */
void foundation_page(void);

EXPORT("start") bool page_start(int32_t width, int32_t height, float scale, bool dark,
                                bool still) {
    page.width = width;
    page.height = height;
    page.scale = scale;
    page.dark = dark;
    page.still = still;
    page.pause = -1;
    page.ready = paint_open(&page.paint);
    if (page.ready)
        foundation_page();
    return page.ready && page.answer != NULL;
}

/* The kinds are those of foundation_window_next. The clock counts milliseconds. */
EXPORT("tell") void page_tell(int32_t kind, float x, float y, double clock, size_t text_size) {
    page.clock = clock;
    page.text_size = text_size;
    page.used = false;
    page.answer(kind, x, y, page.data);
}

EXPORT("resize") void page_resize(int32_t width, int32_t height, float scale) {
    page.width = width;
    page.height = height;
    if (scale != page.scale)
        page.paint.atlas_full = true;
    page.scale = scale;
}

/* The browser has other fonts now, so every letter is drawn again. */
EXPORT("forget") void page_forget(void) {
    page.paint.atlas_full = true;
}

EXPORT("dark") void page_dark(bool dark) {
    page.dark = dark;
}

EXPORT("still") void page_still(bool still) {
    page.still = still;
}

/* Room for the text of the next event. */
EXPORT("text") char* page_text(size_t size) {
    return grow(&page.text, &page.text_room, size) ? page.text : NULL;
}

EXPORT("used") bool page_used(void) {
    return page.used;
}

EXPORT("cursor") int32_t page_cursor(void) {
    return page.cursor;
}

/* 0 when nobody writes, 1 in a field with one line and 2 in one with more. */
EXPORT("writes") int32_t page_writes(void) {
    return page.writes ? 1 + page.lines : 0;
}

EXPORT("caretX") float page_caret_x(void) {
    return page.caret_x;
}

EXPORT("caretY") float page_caret_y(void) {
    return page.caret_y;
}

EXPORT("caretHeight") float page_caret_height(void) {
    return page.caret_height;
}

EXPORT("value") const char* page_value(void) {
    return page.value;
}

EXPORT("valueSize") size_t page_value_size(void) {
    return page.value_size;
}

EXPORT("caret") size_t page_caret(void) {
    return page.caret;
}

EXPORT("anchor") size_t page_anchor(void) {
    return page.anchor;
}

EXPORT("readings") const page_reading* page_readings(void) {
    return page.readings;
}

EXPORT("readingCount") size_t page_reading_count(void) {
    return page.reading_count;
}

EXPORT("spoken") const char* page_spoken(void) {
    return page.spoken;
}

/* The number of the field that somebody writes in, or 0. */
EXPORT("field") int32_t page_field(void) {
    return page.field;
}

EXPORT("shapes") const paint_shape* page_shapes(void) {
    return page.paint.shapes;
}

EXPORT("count") size_t page_count(void) {
    return page.paint.count;
}

/* The parts of the shapes, each with its own area. */
EXPORT("parts") const paint_part* page_parts(void) {
    return page.paint.parts;
}

EXPORT("partCount") size_t page_part_count(void) {
    return page.paint.part_count;
}

/* The letters, when they are not the same as the last time, and NULL otherwise. */
EXPORT("letters") const uint8_t* page_letters(void) {
    const bool changed = page.paint.atlas_changed;
    page.paint.atlas_changed = false;
    return changed ? page.paint.atlas : NULL;
}

EXPORT("color") uint32_t page_color(void) {
    return page.color;
}

EXPORT("drawings") uint32_t page_drawings(void) {
    return page.drawings;
}

EXPORT("pause") int32_t page_pause(void) {
    return page.pause;
}

EXPORT("failure") const char* page_failure(void) {
    return failure;
}

EXPORT("failureSize") size_t page_failure_size(void) {
    return failure_size;
}
