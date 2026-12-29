/* A window of Foundation UI on the canvas of a web page. The page calls the exported functions, and
   reads the shapes and the letters from the memory of the program. */
#include "foundation/freestanding.h"

#include "page.h"
#include "paint.h"

#define EXPORT(name) __attribute__((export_name(name), used))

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

size_t strlen(const char* text) {
    size_t size = 0;
    while (text[size] != 0) {
        __asm__ volatile("");
        size++;
    }
    return size;
}

static struct {
    paint paint;
    int32_t width, height, pause;
    float scale;
    bool dark, still, ready;
    uint32_t color, drawings;
    double clock;
    void (*answer)(int32_t kind, float x, float y, void* data);
    void* data;
    char text[256];
    size_t text_size;
} page;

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

void foundation_window_quad(uint64_t handle, float x1, float y1, float x2, float y2, float x3,
                            float y3, float x4, float y4, uint32_t color) {
    const float corners[8] = {x1, y1, x2, y2, x3, y3, x4, y4};
    (void)handle;
    paint_quad(&page.paint, corners, color);
}

void foundation_window_text(uint64_t handle, const fdn_string* text, float x, float y, float width,
                            float height, float size, int32_t weight, bool mono, float spacing,
                            float lean, float shift, bool clip, uint32_t color) {
    const paint_text style = {.x = x, .y = y, .width = width, .height = height, .size = size,
                              .spacing = spacing, .lean = lean, .shift = shift, .weight = weight,
                              .mono = mono, .clip = clip};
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
    page.answer(kind, x, y, page.data);
}

EXPORT("resize") void page_resize(int32_t width, int32_t height, float scale) {
    page.width = width;
    page.height = height;
    if (scale != page.scale)
        page.paint.atlas_full = true;
    page.scale = scale;
}

EXPORT("dark") void page_dark(bool dark) {
    page.dark = dark;
}

EXPORT("still") void page_still(bool still) {
    page.still = still;
}

EXPORT("text") char* page_text(void) {
    return page.text;
}

EXPORT("shapes") const paint_shape* page_shapes(void) {
    return page.paint.shapes;
}

EXPORT("count") size_t page_count(void) {
    return page.paint.count;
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
