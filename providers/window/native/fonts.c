/* Finds the font of the system that has a letter. The libraries of the system are looked for when the
   program runs, so it also starts where they are missing. */
#include "fonts.h"

#include <SDL3/SDL.h>

#include "letters.h"

const char* fonts_language(void) {
    static char language[32];
    static bool asked;
    if (!asked) {
        int count = 0;
        SDL_Locale** found = SDL_GetPreferredLocales(&count);
        if (found != NULL && count > 0) {
            SDL_strlcpy(language, found[0]->language, sizeof language);
            if (found[0]->country != NULL) {
                SDL_strlcat(language, "-", sizeof language);
                SDL_strlcat(language, found[0]->country, sizeof language);
            }
        }
        SDL_free(found);
        asked = true;
    }
    return language;
}

/* Whether a font of a file has the letter, and colors when these are wanted. */
static bool fonts_try(const fonts_wish* wish, const char* path, uint32_t index) {
    foundation_letters_font* font = foundation_letters_open(path, index, wish->weight);
    const bool found = font != NULL && foundation_letters_has(font, wish->letter) &&
                       (!wish->emoji || foundation_letters_colors(font));
    foundation_letters_close(font);
    return found;
}

static int SDLCALL fonts_order(const void* left, const void* right) {
    return SDL_strcmp(*(char* const*)left, *(char* const*)right);
}

/* Looks into every font of a folder, in the order of their names. */
static bool fonts_look(const fonts_wish* wish, const char* folder, char path[FONTS_PATH],
                       uint32_t* index) {
    int count = 0;
    bool found = false;
    char** names = SDL_GlobDirectory(folder, NULL, 0, &count);
    if (names == NULL)
        return false;
    SDL_qsort(names, (size_t)count, sizeof *names, fonts_order);
    for (int i = 0; i < count && !found; i++) {
        const char* end = SDL_strrchr(names[i], '.');
        if (end == NULL || (SDL_strcasecmp(end, ".ttf") != 0 && SDL_strcasecmp(end, ".otf") != 0 &&
                            SDL_strcasecmp(end, ".ttc") != 0 && SDL_strcasecmp(end, ".otc") != 0))
            continue;
        SDL_snprintf(path, FONTS_PATH, "%s/%s", folder, names[i]);
        const uint32_t fonts = foundation_letters_count(path);
        for (*index = 0; *index < fonts && !found; ++*index)
            found = fonts_try(wish, path, *index);
        if (found)
            --*index;
    }
    SDL_free(names);
    return found;
}

#if defined(_WIN32)

typedef struct fonts_known {
    uint32_t first, last;
    /* The files for normal and for heavy letters. */
    const char *normal, *heavy;
} fonts_known;

static bool fonts_system(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    /* Every Windows has these. Its other fonts are looked for one after the other. */
    static const fonts_known known[] = {
        {0x0000, 0x08FF, "segoeui.ttf", "segoeuib.ttf"},
        {0x0900, 0x0DFF, "Nirmala.ttc", "Nirmala.ttc"},
        {0x0900, 0x0DFF, "Nirmala.ttf", "NirmalaB.ttf"},
        {0x0E00, 0x0EFF, "LeelawUI.ttf", "LeelaUIb.ttf"},
        {0x0F00, 0x0FFF, "himalaya.ttf", "himalaya.ttf"},
        {0x1000, 0x109F, "mmrtext.ttf", "mmrtextb.ttf"},
        {0x10A0, 0x10FF, "segoeui.ttf", "segoeuib.ttf"},
        {0x1100, 0x11FF, "malgun.ttf", "malgunbd.ttf"},
        {0x1200, 0x139F, "ebrima.ttf", "ebrimabd.ttf"},
        {0x13A0, 0x167F, "gadugi.ttf", "gadugib.ttf"},
        {0x1780, 0x17FF, "LeelawUI.ttf", "LeelaUIb.ttf"},
        {0x1800, 0x18AF, "monbaiti.ttf", "monbaiti.ttf"},
        {0x1E00, 0x2BFF, "segoeui.ttf", "segoeuib.ttf"},
        {0x2000, 0x2BFF, "seguisym.ttf", "seguisym.ttf"},
        {0xAC00, 0xD7FF, "malgun.ttf", "malgunbd.ttf"},
        {0xFB1D, 0xFDFF, "segoeui.ttf", "segoeuib.ttf"},
        {0xFE70, 0xFEFF, "segoeui.ttf", "segoeuib.ttf"},
        {0x1F000, 0x1FBFF, "seguisym.ttf", "seguisym.ttf"},
    };
    static const fonts_known east[] = {
        {0x2E80, 0x3FFFF, "YuGothM.ttc", "YuGothB.ttc"},
        {0x2E80, 0x3FFFF, "msgothic.ttc", "msgothic.ttc"},
        {0x2E80, 0x3FFFF, "msyh.ttc", "msyhbd.ttc"},
        {0x2E80, 0x3FFFF, "msjh.ttc", "msjhbd.ttc"},
        {0x2E80, 0x3FFFF, "malgun.ttf", "malgunbd.ttf"},
        {0x2E80, 0x3FFFF, "simsunb.ttf", "simsunb.ttf"},
    };
    const char* root = SDL_getenv("SystemRoot");
    const char* own = SDL_getenv("LOCALAPPDATA");
    const char* language = fonts_language();
    const bool heavy = wish->weight >= 600;
    char folder[FONTS_PATH];
    SDL_snprintf(folder, sizeof folder, "%s\\Fonts", root == NULL ? "C:\\Windows" : root);
    *index = 0;
    if (wish->emoji) {
        SDL_snprintf(path, FONTS_PATH, "%s\\seguiemj.ttf", folder);
        if (fonts_try(wish, path, 0))
            return true;
    }
    for (size_t i = 0; i < SDL_arraysize(known); i++) {
        if (wish->letter < known[i].first || wish->letter > known[i].last)
            continue;
        SDL_snprintf(path, FONTS_PATH, "%s\\%s", folder,
                     heavy ? known[i].heavy : known[i].normal);
        if (fonts_try(wish, path, 0))
            return true;
    }
    /* The same letter of China, Japan and Korea has a different look in each of them. */
    size_t start = 0;
    if (SDL_strncmp(language, "zh", 2) == 0)
        start = SDL_strstr(language, "TW") != NULL || SDL_strstr(language, "HK") != NULL ? 3 : 2;
    if (SDL_strncmp(language, "ko", 2) == 0)
        start = 4;
    for (size_t i = 0; wish->letter >= 0x2E80 && i < SDL_arraysize(east); i++) {
        const fonts_known* one = &east[(start + i) % SDL_arraysize(east)];
        SDL_snprintf(path, FONTS_PATH, "%s\\%s", folder, heavy ? one->heavy : one->normal);
        if (fonts_try(wish, path, 0))
            return true;
    }
    if (fonts_look(wish, folder, path, index))
        return true;
    if (own == NULL)
        return false;
    SDL_snprintf(folder, sizeof folder, "%s\\Microsoft\\Windows\\Fonts", own);
    return fonts_look(wish, folder, path, index);
}

#elif defined(__APPLE__)

typedef struct fonts_range {
    long start, length;
} fonts_range;

/* Asks Core Text, which knows the font that macOS takes for a text. */
static bool fonts_ask(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    typedef const void* (*text_maker)(const void*, const char*, uint32_t);
    typedef void (*release)(const void*);
    typedef unsigned char (*file_reader)(const void*, unsigned char, uint8_t*, long);
    typedef unsigned char (*text_reader)(const void*, char*, long, uint32_t);
    typedef long (*length_reader)(const void*);
    typedef const void* (*font_maker)(uint32_t, double, const void*);
    typedef const void* (*font_finder)(const void*, const void*, fonts_range);
    typedef const void* (*part_reader)(const void*, const void*);
    typedef const void* (*name_reader)(const void*);
    static SDL_SharedObject *core, *text;
    const uint32_t utf8 = 0x08000100;
    char letter[8] = {0}, name[256];
    bool found = false;
    if (core == NULL) {
        core = SDL_LoadObject("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
        text = SDL_LoadObject("/System/Library/Frameworks/CoreText.framework/CoreText");
    }
    if (core == NULL || text == NULL)
        return false;
    text_maker make = (text_maker)SDL_LoadFunction(core, "CFStringCreateWithCString");
    release drop = (release)SDL_LoadFunction(core, "CFRelease");
    file_reader file = (file_reader)SDL_LoadFunction(core, "CFURLGetFileSystemRepresentation");
    text_reader words = (text_reader)SDL_LoadFunction(core, "CFStringGetCString");
    length_reader size = (length_reader)SDL_LoadFunction(core, "CFStringGetLength");
    font_maker base = (font_maker)SDL_LoadFunction(text, "CTFontCreateUIFontForLanguage");
    font_finder match = (font_finder)SDL_LoadFunction(text, "CTFontCreateForString");
    part_reader part = (part_reader)SDL_LoadFunction(text, "CTFontCopyAttribute");
    name_reader title = (name_reader)SDL_LoadFunction(text, "CTFontCopyPostScriptName");
    const void* const* place = (const void* const*)SDL_LoadFunction(text, "kCTFontURLAttribute");
    if (make == NULL || drop == NULL || file == NULL || words == NULL || size == NULL ||
        base == NULL || match == NULL || part == NULL || title == NULL || place == NULL)
        return false;
    SDL_UCS4ToUTF8(wish->letter, letter);
    /* The numbers 2 and 3 are the normal and the heavy font of the system. */
    const void* sample = make(NULL, letter, utf8);
    const void* usual = base(wish->weight >= 600 ? 3 : 2, 16.0, NULL);
    const void* font = sample == NULL || usual == NULL
                           ? NULL
                           : match(usual, sample, (fonts_range){0, size(sample)});
    const void* url = font == NULL ? NULL : part(font, *place);
    const void* called = font == NULL ? NULL : title(font);
    if (url != NULL && called != NULL && file(url, 1, (uint8_t*)path, FONTS_PATH) &&
        words(called, name, sizeof name, utf8)) {
        *index = foundation_letters_find(path, name);
        found = fonts_try(wish, path, *index);
    }
    const void* taken[] = {sample, usual, font, url, called};
    for (size_t i = 0; i < SDL_arraysize(taken); i++)
        if (taken[i] != NULL)
            drop(taken[i]);
    return found;
}

static bool fonts_system(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    if (fonts_ask(wish, path, index))
        return true;
    return fonts_look(wish, "/System/Library/Fonts", path, index) ||
           fonts_look(wish, "/Library/Fonts", path, index);
}

#else

/* Asks Fontconfig, which knows the fonts of the desktop and the wishes of the person. */
static bool fonts_ask(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    typedef void* (*maker)(void);
    typedef int (*letter_adder)(void*, uint32_t);
    typedef int (*set_adder)(void*, const char*, const void*);
    typedef int (*text_adder)(void*, const char*, const unsigned char*);
    typedef int (*number_adder)(void*, const char*, int);
    typedef int (*change)(void*, void*, int);
    typedef void (*finish)(void*);
    typedef void* (*finder)(void*, void*, int*);
    typedef int (*text_reader)(const void*, const char*, int, unsigned char**);
    typedef int (*number_reader)(const void*, const char*, int, int*);
    typedef double (*weigher)(double);
    static SDL_SharedObject* library;
    static bool asked;
    if (!asked)
        library = SDL_LoadObject("libfontconfig.so.1");
    asked = true;
    if (library == NULL)
        return false;
    maker pattern_new = (maker)SDL_LoadFunction(library, "FcPatternCreate");
    maker set_new = (maker)SDL_LoadFunction(library, "FcCharSetCreate");
    letter_adder add_letter = (letter_adder)SDL_LoadFunction(library, "FcCharSetAddChar");
    set_adder add_set = (set_adder)SDL_LoadFunction(library, "FcPatternAddCharSet");
    text_adder add_text = (text_adder)SDL_LoadFunction(library, "FcPatternAddString");
    number_adder add_number = (number_adder)SDL_LoadFunction(library, "FcPatternAddInteger");
    number_adder add_choice = (number_adder)SDL_LoadFunction(library, "FcPatternAddBool");
    change substitute = (change)SDL_LoadFunction(library, "FcConfigSubstitute");
    finish defaults = (finish)SDL_LoadFunction(library, "FcDefaultSubstitute");
    finish pattern_drop = (finish)SDL_LoadFunction(library, "FcPatternDestroy");
    finish set_drop = (finish)SDL_LoadFunction(library, "FcCharSetDestroy");
    finder match = (finder)SDL_LoadFunction(library, "FcFontMatch");
    text_reader get_text = (text_reader)SDL_LoadFunction(library, "FcPatternGetString");
    number_reader get_number = (number_reader)SDL_LoadFunction(library, "FcPatternGetInteger");
    weigher weigh = (weigher)SDL_LoadFunction(library, "FcWeightFromOpenTypeDouble");
    if (pattern_new == NULL || set_new == NULL || add_letter == NULL || add_set == NULL ||
        add_text == NULL || add_number == NULL || add_choice == NULL || substitute == NULL ||
        defaults == NULL || pattern_drop == NULL || set_drop == NULL || match == NULL ||
        get_text == NULL || get_number == NULL)
        return false;
    void *pattern = pattern_new(), *letters = set_new(), *found = NULL;
    const char* family = wish->emoji ? "emoji" : wish->mono ? "monospace" : "sans-serif";
    const int weight = weigh == NULL ? wish->weight >= 600 ? 200 : 80 : (int)weigh(wish->weight);
    int result = 0, number = 0;
    unsigned char* file = NULL;
    if (pattern != NULL && letters != NULL) {
        add_letter(letters, wish->letter);
        add_set(pattern, "charset", letters);
        add_text(pattern, "family", (const unsigned char*)family);
        add_number(pattern, "weight", weight);
        add_choice(pattern, "scalable", !wish->emoji);
        if (wish->emoji)
            add_choice(pattern, "color", 1);
        if (fonts_language()[0] != 0)
            add_text(pattern, "lang", (const unsigned char*)fonts_language());
        substitute(NULL, pattern, 0);
        defaults(pattern);
        found = match(NULL, pattern, &result);
    }
    bool ready = found != NULL && get_text(found, "file", 0, &file) == 0;
    if (ready) {
        /* The upper half of the number names a variation of the font. */
        if (get_number(found, "index", 0, &number) != 0)
            number = 0;
        *index = (uint32_t)number & 0xFFFF;
        SDL_strlcpy(path, (const char*)file, FONTS_PATH);
        ready = fonts_try(wish, path, *index);
    }
    if (found != NULL)
        pattern_drop(found);
    if (letters != NULL)
        set_drop(letters);
    if (pattern != NULL)
        pattern_drop(pattern);
    return ready;
}

static bool fonts_system(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    return fonts_ask(wish, path, index) || fonts_look(wish, "/usr/share/fonts", path, index) ||
           fonts_look(wish, "/usr/local/share/fonts", path, index);
}

#endif

/* The folder in FOUNDATION_FONTS comes before the fonts of the system. */
bool fonts_find(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index) {
    const char* folder = SDL_getenv("FOUNDATION_FONTS");
    if (folder != NULL && folder[0] != 0 && fonts_look(wish, folder, path, index))
        return true;
    if (fonts_system(wish, path, index))
        return true;
    /* A picture with colors can be missing where the same letter has a plain form. */
    if (!wish->emoji)
        return false;
    fonts_wish plain = *wish;
    plain.emoji = false;
    return fonts_system(&plain, path, index);
}
