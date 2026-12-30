/* What a window asks its system and SDL does not answer. */
#include <SDL3/SDL.h>

#include "system.h"

#if defined(__APPLE__)
#include <dispatch/dispatch.h>
#include <signal.h>

/* SDL sees a signal at the next event of the window, and on macOS a window at rest waits for that
   event without an end. So the main queue brings the signal as an event. */
static const int signals[] = {SIGINT, SIGTERM};
static dispatch_source_t sources[SDL_arraysize(signals)];
static int windows;

/* SDL leaves a signal alone that has a function. */
static void signal_comes(int number) {
    (void)number;
}

static void signal_tell(void* nothing) {
    (void)nothing;
    SDL_PushEvent(&(SDL_Event){.type = SDL_EVENT_QUIT});
}

static void signal_watch(size_t at) {
    struct sigaction action;
    if (sigaction(signals[at], NULL, &action) != 0 || action.sa_handler != SIG_DFL)
        return;
    sources[at] = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, (uintptr_t)signals[at], 0,
                                         dispatch_get_main_queue());
    if (sources[at] == NULL)
        return;
    action.sa_handler = signal_comes;
    sigaction(signals[at], &action, NULL);
    dispatch_source_set_event_handler_f(sources[at], signal_tell);
    dispatch_resume(sources[at]);
}

static void signal_leave(size_t at) {
    struct sigaction action;
    if (sources[at] == NULL)
        return;
    dispatch_source_cancel(sources[at]);
    dispatch_release(sources[at]);
    sources[at] = NULL;
    if (sigaction(signals[at], NULL, &action) == 0 && action.sa_handler == signal_comes) {
        action.sa_handler = SIG_DFL;
        sigaction(signals[at], &action, NULL);
    }
}

void system_window(bool open) {
    windows += open ? 1 : -1;
    if (windows != (open ? 1 : 0))
        return;
    for (size_t at = 0; at < SDL_arraysize(signals); at++) {
        if (open)
            signal_watch(at);
        else
            signal_leave(at);
    }
}

#else

void system_window(bool open) {
    (void)open;
}

#endif

/* The libraries are looked for when the program runs, so it also starts where they are missing. */
static SDL_FunctionPointer system_call(SDL_SharedObject* library, const char* name) {
    return library == NULL ? NULL : SDL_LoadFunction(library, name);
}

#if defined(_WIN32)

/* The switch "Animation effects" of the accessibility settings. */
static bool system_still(void) {
    typedef int(__stdcall * ask)(unsigned int action, unsigned int number, void* value,
                                 unsigned int change);
    int moves = 1;
    SDL_SharedObject* library = SDL_LoadObject("user32.dll");
    ask call = (ask)system_call(library, "SystemParametersInfoW");
    if (call != NULL && call(0x1042, 0, &moves, 0) == 0)
        moves = 1;
    SDL_UnloadObject(library);
    return moves == 0;
}

#elif defined(__APPLE__)

/* The switch "Reduce motion" of the accessibility settings. */
static bool system_still(void) {
    typedef const void* (*text_maker)(const void* allocator, const char* text, uint32_t encoding);
    typedef unsigned char (*ask)(const void* key, const void* program, unsigned char* valid);
    typedef void (*release)(const void* value);
    SDL_SharedObject* library =
        SDL_LoadObject("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
    text_maker make = (text_maker)system_call(library, "CFStringCreateWithCString");
    ask call = (ask)system_call(library, "CFPreferencesGetAppBooleanValue");
    release drop = (release)system_call(library, "CFRelease");
    bool still = false;
    if (make != NULL && call != NULL && drop != NULL) {
        const uint32_t utf8 = 0x08000100;
        const void* key = make(NULL, "reduceMotion", utf8);
        const void* program = make(NULL, "com.apple.universalaccess", utf8);
        unsigned char valid = 0;
        if (key != NULL && program != NULL)
            still = call(key, program, &valid) != 0 && valid != 0;
        if (key != NULL)
            drop(key);
        if (program != NULL)
            drop(program);
    }
    SDL_UnloadObject(library);
    return still;
}

#else

/* The setting "enable-animations" of the desktop, which GNOME and those like it have. */
static bool system_still(void) {
    static const char name[] = "org.gnome.desktop.interface", key[] = "enable-animations";
    static int (*read)(void*, const char*);
    static void* settings;
    static bool asked;
    if (!asked) {
        SDL_SharedObject* library = SDL_LoadObject("libgio-2.0.so.0");
        void* (*source)(void) =
            (void* (*)(void))system_call(library, "g_settings_schema_source_get_default");
        void* (*find)(void*, const char*, int) = (void* (*)(void*, const char*, int))system_call(
            library, "g_settings_schema_source_lookup");
        int (*has)(void*, const char*) =
            (int (*)(void*, const char*))system_call(library, "g_settings_schema_has_key");
        void* (*open)(const char*) = (void* (*)(const char*))system_call(library, "g_settings_new");
        read = (int (*)(void*, const char*))system_call(library, "g_settings_get_boolean");
        void* schemas = source == NULL ? NULL : source();
        void* schema = schemas == NULL || find == NULL ? NULL : find(schemas, name, 1);
        /* The library starts threads of its own, so it stays loaded. */
        if (schema != NULL && has != NULL && open != NULL && has(schema, key) != 0)
            settings = open(name);
        asked = true;
    }
    return settings != NULL && read != NULL && read(settings, key) == 0;
}

#endif

/* Whether somebody asked the system for less movement. */
bool foundation_window_still(void) {
    return system_still();
}
