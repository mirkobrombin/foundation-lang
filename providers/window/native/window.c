/* Windows of Foundation UI on SDL 3 and its GPU interface: Vulkan on Linux, Metal on macOS, and
   Direct3D 12 or Vulkan on Windows. */
#include <SDL3/SDL.h>
#include <foundation/runtime.h>

#include "paint.h"
#include "reader.h"
#include "shaders.inc"
#include "system.h"

enum window_event {
    WINDOW_NOTHING = 0,
    WINDOW_CLOSE = 1,
    WINDOW_DOWN = 2,
    WINDOW_MOVE = 3,
    WINDOW_UP = 4,
    WINDOW_WHEEL = 5,
    WINDOW_TEXT = 6,
    WINDOW_KEY = 7,
    WINDOW_CHANGED = 8,
    WINDOW_THEME = 9,
    WINDOW_LEAVE = 10,
    WINDOW_DRAG = 11,
    WINDOW_EXTEND = 12,
    WINDOW_COMPOSE = 13,
    WINDOW_ACTIVE = 14,
    WINDOW_AWAY = 15,
    WINDOW_KEY_UP = 18,
};

typedef struct window {
    SDL_Window* window;
    SDL_GPUDevice* device;
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUTextureFormat format;
    SDL_GPUTexture* letters;
    SDL_GPUSampler* sampler;
    SDL_GPUBuffer* shapes;
    SDL_GPUTransferBuffer* moving;
    Uint32 room;
    paint paint;
    /* The text, the key or the draft of the last event. */
    char* text;
    /* Whether a field receives the text, and where its caret is. */
    bool writes, lines;
    SDL_Rect caret;
    SDL_Cursor* cursors[4];
    int32_t cursor;
    reader* reader;
    /* Whether it is on the screen, and not only a place for pictures. */
    bool shown;
} window;

static window* window_from(uint64_t handle) {
    return (window*)(uintptr_t)handle;
}

/* The program counts in points. A system that makes everything larger has more units of the window in
   each: macOS and Wayland do that alone, and Windows and X11 leave it to the program. */
static float window_zoom(const window* self) {
    const float scale = self->window == NULL ? 0 : SDL_GetWindowDisplayScale(self->window);
    const float density = self->window == NULL ? 0 : SDL_GetWindowPixelDensity(self->window);
    return scale > 0 && density > 0 ? scale / density : 1;
}

static void window_free(window* self) {
    if (self == NULL)
        return;
    reader_close(self->reader);
    if (self->device != NULL) {
        SDL_WaitForGPUIdle(self->device);
        SDL_ReleaseGPUBuffer(self->device, self->shapes);
        SDL_ReleaseGPUTransferBuffer(self->device, self->moving);
        SDL_ReleaseGPUTexture(self->device, self->letters);
        SDL_ReleaseGPUSampler(self->device, self->sampler);
        SDL_ReleaseGPUGraphicsPipeline(self->device, self->pipeline);
        if (self->window != NULL)
            SDL_ReleaseWindowFromGPUDevice(self->device, self->window);
        SDL_DestroyGPUDevice(self->device);
    }
    if (self->window != NULL)
        SDL_DestroyWindow(self->window);
    for (size_t at = 0; at < SDL_arraysize(self->cursors); at += 1)
        if (self->cursors[at] != NULL)
            SDL_DestroyCursor(self->cursors[at]);
    paint_close(&self->paint);
    if (self->shown)
        system_window(false);
    SDL_free(self->text);
    SDL_free(self);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

#if defined(_WIN32)
/* What the compiler of shaders of Windows returns: the start of ID3DBlob. */
typedef struct blob {
    const struct {
        void* query;
        void* add;
        unsigned long(__stdcall* release)(struct blob* self);
        void*(__stdcall* pointer)(struct blob* self);
        size_t(__stdcall* size)(struct blob* self);
    }* calls;
} blob;

typedef long(__stdcall* shader_compiler)(const void* source, size_t size, const char* name,
                                         const void* defines, void* include, const char* entry,
                                         const char* profile, unsigned int flags,
                                         unsigned int effects, blob** code, blob** errors);

/* Direct3D 12 takes compiled shaders, and every Windows has the compiler for them. */
static SDL_GPUShader* window_compiled_shader(SDL_GPUDevice* device, SDL_GPUShaderCreateInfo info,
                                             bool fragment) {
    SDL_GPUShader* shader = NULL;
    SDL_SharedObject* library = SDL_LoadObject("d3dcompiler_47.dll");
    shader_compiler compile =
        library == NULL ? NULL : (shader_compiler)SDL_LoadFunction(library, "D3DCompile");
    if (compile != NULL) {
        const unsigned int best = 1u << 15;
        blob *code = NULL, *errors = NULL;
        const long result = compile(fragment ? shape_frag_hlsl : shape_vert_hlsl,
                                    fragment ? sizeof shape_frag_hlsl : sizeof shape_vert_hlsl,
                                    NULL, NULL, NULL, "main", fragment ? "ps_5_1" : "vs_5_1", best,
                                    0, &code, &errors);
        if (result >= 0 && code != NULL) {
            info.format = SDL_GPU_SHADERFORMAT_DXBC;
            info.entrypoint = "main";
            info.code = code->calls->pointer(code);
            info.code_size = code->calls->size(code);
            shader = SDL_CreateGPUShader(device, &info);
        } else {
            SDL_SetError("Windows did not compile a shader: %.*s",
                         errors == NULL ? 0 : (int)errors->calls->size(errors),
                         errors == NULL ? "" : (const char*)errors->calls->pointer(errors));
        }
        if (code != NULL)
            code->calls->release(code);
        if (errors != NULL)
            errors->calls->release(errors);
    }
    SDL_UnloadObject(library);
    return shader;
}
#endif

static SDL_GPUShader* window_shader(SDL_GPUDevice* device, bool fragment) {
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    SDL_GPUShaderCreateInfo info = {
        .stage = fragment ? SDL_GPU_SHADERSTAGE_FRAGMENT : SDL_GPU_SHADERSTAGE_VERTEX,
        .num_samplers = fragment ? 1 : 0,
        .num_uniform_buffers = fragment ? 0 : 1,
    };
    if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
        info.entrypoint = "main";
        info.code = fragment ? shape_frag_spv : shape_vert_spv;
        info.code_size = fragment ? sizeof shape_frag_spv : sizeof shape_vert_spv;
    } else if ((formats & SDL_GPU_SHADERFORMAT_MSL) != 0) {
        info.format = SDL_GPU_SHADERFORMAT_MSL;
        info.entrypoint = "main0";
        info.code = fragment ? shape_frag_msl : shape_vert_msl;
        info.code_size = fragment ? sizeof shape_frag_msl : sizeof shape_vert_msl;
    } else {
#if defined(_WIN32)
        return window_compiled_shader(device, info, fragment);
#else
        return NULL;
#endif
    }
    return SDL_CreateGPUShader(device, &info);
}

static SDL_GPUGraphicsPipeline* window_pipeline(SDL_GPUDevice* device,
                                                SDL_GPUTextureFormat format) {
    SDL_GPUShader* vertex = window_shader(device, false);
    SDL_GPUShader* fragment = window_shader(device, true);
    SDL_GPUGraphicsPipeline* pipeline = NULL;
    const SDL_GPUVertexBufferDescription buffer = {
        .slot = 0,
        .pitch = sizeof(paint_shape),
        .input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE,
    };
    SDL_GPUVertexAttribute attributes[7];
    for (Uint32 i = 0; i < 7; i++)
        attributes[i] = (SDL_GPUVertexAttribute){
            .location = i,
            .buffer_slot = 0,
            .format = i < 4 ? SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4
                            : SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
            .offset = i < 4 ? i * 16 : 64 + (i - 4) * 4,
        };
    /* The shaders give colors that are multiplied by their alpha. */
    const SDL_GPUColorTargetDescription target = {
        .format = format,
        .blend_state =
            {
                .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
                .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                .color_blend_op = SDL_GPU_BLENDOP_ADD,
                .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
                .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
                .enable_blend = true,
            },
    };
    if (vertex != NULL && fragment != NULL)
        pipeline = SDL_CreateGPUGraphicsPipeline(
            device, &(SDL_GPUGraphicsPipelineCreateInfo){
                        .vertex_shader = vertex,
                        .fragment_shader = fragment,
                        .vertex_input_state = {&buffer, 1, attributes, 7},
                        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
                        .target_info = {.color_target_descriptions = &target,
                                        .num_color_targets = 1},
                    });
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    return pipeline;
}

/* Opens the window with the wanted size, or as large as the screen lets it be with its title. */
static bool window_show(window* self, const char* title, int width, int height) {
    SDL_Rect room = {0}, now = {0};
    int top = 0, left = 0, bottom = 0, right = 0;
    self->window = SDL_CreateWindow(
        title, width, height,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (self->window == NULL)
        return false;
    const float zoom = window_zoom(self);
    int wide = (int)((float)width * zoom), high = (int)((float)height * zoom);
    const bool known = SDL_GetWindowBordersSize(self->window, &top, &left, &bottom, &right);
#if defined(__APPLE__)
    /* SDL does not measure the title of macOS, which has 28 or 32 points. */
    if (!known)
        top = 32;
#else
    (void)known;
#endif
    const bool measured =
        SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(self->window), &room);
    if (measured) {
        room = (SDL_Rect){room.x + left, room.y + top, room.w - left - right, room.h - top - bottom};
        wide = SDL_min(wide, room.w);
        high = SDL_min(high, room.h);
    }
    const bool other = wide != width || high != height;
    if (other)
        SDL_SetWindowSize(self->window, wide, high);
    SDL_GetWindowPosition(self->window, &now.x, &now.y);
    /* A window that fits stays where the system puts it. */
    if (measured && (other || now.x < room.x || now.y < room.y ||
                     now.x + wide > room.x + room.w || now.y + high > room.y + room.h))
        SDL_SetWindowPosition(self->window, room.x + (room.w - wide) / 2,
                              room.y + (room.h - high) / 2);
    return SDL_ShowWindow(self->window);
}

static bool window_prepare(window* self, const char* title, int width, int height, bool hidden) {
#if defined(_WIN32)
    const SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_SPIRV;
#else
    const SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_SPIRV;
#endif
    self->device = SDL_CreateGPUDevice(formats, false, NULL);
    if (self->device == NULL)
        return false;
    self->format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    if (!hidden) {
        if (!window_show(self, title, width, height) ||
            !SDL_ClaimWindowForGPUDevice(self->device, self->window))
            return false;
        self->format = SDL_GetGPUSwapchainTextureFormat(self->device, self->window);
    }
    self->pipeline = window_pipeline(self->device, self->format);
    self->letters = SDL_CreateGPUTexture(self->device, &(SDL_GPUTextureCreateInfo){
                                                           .type = SDL_GPU_TEXTURETYPE_2D,
                                                           .format = SDL_GPU_TEXTUREFORMAT_R8_UNORM,
                                                           .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                                           .width = PAINT_ATLAS_SIZE,
                                                           .height = PAINT_ATLAS_SIZE,
                                                           .layer_count_or_depth = 1,
                                                           .num_levels = 1,
                                                       });
    self->sampler = SDL_CreateGPUSampler(
        self->device, &(SDL_GPUSamplerCreateInfo){
                          .min_filter = SDL_GPU_FILTER_LINEAR,
                          .mag_filter = SDL_GPU_FILTER_LINEAR,
                          .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
                          .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
                          .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
                      });
    return self->pipeline != NULL && self->letters != NULL && self->sampler != NULL &&
           paint_open(&self->paint);
}

/* Opens a window, or only a place to draw pictures when hidden is true. */
int32_t foundation_window_open(const fdn_string* title, int32_t width, int32_t height, bool hidden,
                               uint64_t* handle) {
    *handle = 0;
#if !defined(_WIN32) && !defined(__APPLE__)
    /* A picture needs no screen, so it works where there is none. */
    if (hidden && !SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetHint(SDL_HINT_VIDEO_DRIVER) == NULL)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
#endif
    if (!hidden)
        system_window(true);
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        if (!hidden)
            system_window(false);
        return -1;
    }
    window* self = SDL_calloc(1, sizeof *self);
    char* name = SDL_strndup(title->data, title->length);
    if (self != NULL)
        self->shown = !hidden;
    bool ready = self != NULL && name != NULL && window_prepare(self, name, width, height, hidden);
    SDL_free(name);
    if (!ready) {
        if (self != NULL) {
            window_free(self);
        } else {
            if (!hidden)
                system_window(false);
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
        return -1;
    }
    if (!hidden)
        self->reader = reader_open(self->window, SDL_GetWindowTitle(self->window));
    *handle = (uint64_t)(uintptr_t)self;
    return 0;
}

void foundation_window_close(uint64_t* handle) {
    window_free(window_from(*handle));
    *handle = 0;
}

/* The words of the last failure of SDL. */
fdn_string foundation_window_failure(void) {
    const char* words = SDL_GetError();
    return foundation_runtime_string_copy(&(fdn_string){words, SDL_strlen(words), 0});
}

bool foundation_window_dark(void) {
    return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

uint64_t foundation_window_clock(void) {
    return SDL_GetTicks();
}

void foundation_window_size(uint64_t handle, int32_t* width, int32_t* height) {
    int wide = 0, high = 0;
    SDL_GetWindowSize(window_from(handle)->window, &wide, &high);
    *width = (int32_t)((float)wide / window_zoom(window_from(handle)));
    *height = (int32_t)((float)high / window_zoom(window_from(handle)));
}

/* The names that a page gives to the keys that write nothing. */
static const char* window_key(SDL_Keycode key) {
    switch (key) {
    case SDLK_KP_BACKSPACE:
        return "Backspace";
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return "Enter";
    case SDLK_ESCAPE:
        return "Escape";
    case SDLK_BACKSPACE:
        return "Backspace";
    case SDLK_DELETE:
        return "Delete";
    case SDLK_TAB:
        return "Tab";
    case SDLK_LEFT:
        return "ArrowLeft";
    case SDLK_RIGHT:
        return "ArrowRight";
    case SDLK_UP:
        return "ArrowUp";
    case SDLK_DOWN:
        return "ArrowDown";
    case SDLK_HOME:
        return "Home";
    case SDLK_END:
        return "End";
    case SDLK_PAGEUP:
        return "PageUp";
    case SDLK_PAGEDOWN:
        return "PageDown";
    case SDLK_KP_TAB:
    case SDLK_LEFT_TAB:
        return "Tab";
    case SDLK_LCTRL:
    case SDLK_RCTRL:
        return "Control";
    case SDLK_LSHIFT:
    case SDLK_RSHIFT:
        return "Shift";
    case SDLK_LALT:
    case SDLK_RALT:
        return "Alt";
    case SDLK_LGUI:
    case SDLK_RGUI:
        return "Meta";
    default:
        return SDL_GetKeyName(key);
    }
}

/* A key of the numbers does what is written on it when they are off. */
static SDL_Keycode window_pad_key(SDL_Keycode key, SDL_Keymod held) {
    static const SDL_Keycode places[] = {SDLK_END,   SDLK_DOWN, SDLK_PAGEDOWN, SDLK_LEFT, SDLK_CLEAR,
                                         SDLK_RIGHT, SDLK_HOME, SDLK_UP,       SDLK_PAGEUP};
    if ((held & SDL_KMOD_NUM) != 0)
        return key;
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9)
        return places[key - SDLK_KP_1];
    if (key == SDLK_KP_PERIOD)
        return SDLK_DELETE;
    return key;
}

/* Writes a key as "a", "Enter", "Control+z" or "Shift+ArrowLeft". A key that writes a letter gives
   that letter, so it has the name Shift only together with another one. */
static void window_name_key(window* self, const SDL_KeyboardEvent* event) {
    const SDL_Keycode key = window_pad_key(event->key, event->mod);
    const bool control = (event->mod & SDL_KMOD_CTRL) != 0;
    const bool alt = (event->mod & SDL_KMOD_LALT) != 0;
    const bool meta = (event->mod & SDL_KMOD_GUI) != 0;
    const bool letter = key == event->key && key >= SDLK_SPACE && key != SDLK_DELETE &&
                        (key & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) == 0;
    const bool held = control || alt || meta;
    const char* name = window_key(key);
    char one[8] = {0};
    if (letter) {
        SDL_Keycode code = held ? key : SDL_GetKeyFromScancode(event->scancode, event->mod, false);
        if (code < SDLK_SPACE || (code & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) != 0)
            code = key;
        *SDL_UCS4ToUTF8(code, one) = 0;
        name = one;
    }
    const bool shift = (event->mod & SDL_KMOD_SHIFT) != 0 && (!letter || held) &&
                       SDL_strcmp(name, "Shift") != 0;
    SDL_asprintf(&self->text, "%s%s%s%s%s",
                 control && SDL_strcmp(name, "Control") != 0 ? "Control+" : "",
                 alt && SDL_strcmp(name, "Alt") != 0 ? "Alt+" : "", shift ? "Shift+" : "",
                 meta && SDL_strcmp(name, "Meta") != 0 ? "Meta+" : "", name);
}

/* The caret in the draft of an input method, which counts letters and not bytes. */
static float window_draft_caret(const SDL_TextEditingEvent* event) {
    const char* at = event->text;
    int left = event->start < 0 ? 0x7fffffff : event->start + SDL_max(event->length, 0);
    while (left > 0 && SDL_StepUTF8(&at, NULL) != 0)
        left -= 1;
    return (float)(at - event->text);
}

/* Waits for something to happen, at most for some milliseconds, or for ever below zero. */
int32_t foundation_window_next(uint64_t handle, int32_t milliseconds, float* x, float* y) {
    window* self = window_from(handle);
    SDL_Event event;
    SDL_free(self->text);
    self->text = NULL;
    if (!SDL_WaitEventTimeout(&event, milliseconds))
        return WINDOW_NOTHING;
    if (self->reader != NULL && event.type == self->reader->asks) {
        const float* place = event.user.data1;
        *x = place[0];
        *y = place[1];
        self->text = event.user.data2;
        SDL_free(event.user.data1);
        return event.user.code;
    }
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return WINDOW_CLOSE;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button != SDL_BUTTON_LEFT)
            return WINDOW_NOTHING;
        *x = event.button.x / window_zoom(self);
        *y = event.button.y / window_zoom(self);
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            return WINDOW_UP;
        return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0 ? WINDOW_EXTEND : WINDOW_DOWN;
    case SDL_EVENT_MOUSE_MOTION:
        *x = event.motion.x / window_zoom(self);
        *y = event.motion.y / window_zoom(self);
        return event.motion.which == SDL_TOUCH_MOUSEID ? WINDOW_DRAG : WINDOW_MOVE;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        return WINDOW_LEAVE;
    case SDL_EVENT_MOUSE_WHEEL:
        *x = event.wheel.x;
        *y = event.wheel.y;
        return WINDOW_WHEEL;
    case SDL_EVENT_TEXT_INPUT:
        self->text = SDL_strdup(event.text.text);
        return WINDOW_TEXT;
    case SDL_EVENT_TEXT_EDITING:
        self->text = SDL_strdup(event.edit.text);
        *x = window_draft_caret(&event.edit);
        return WINDOW_COMPOSE;
    case SDL_EVENT_KEY_DOWN:
        window_name_key(self, &event.key);
        return WINDOW_KEY;
    case SDL_EVENT_KEY_UP:
        window_name_key(self, &event.key);
        return WINDOW_KEY_UP;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        reader_active(self->reader, true);
        return WINDOW_ACTIVE;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        reader_active(self->reader, false);
        return WINDOW_AWAY;
    case SDL_EVENT_SYSTEM_THEME_CHANGED:
        return WINDOW_THEME;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_WINDOW_EXPOSED:
        return WINDOW_CHANGED;
    default:
        return WINDOW_NOTHING;
    }
}

static fdn_string window_string(const char* text) {
    const char* words = text == NULL ? "" : text;
    return foundation_runtime_string_copy(&(fdn_string){words, SDL_strlen(words), 0});
}

/* The text or the name of the key of the last event. */
fdn_string foundation_window_words(uint64_t handle) {
    return window_string(window_from(handle)->text);
}

/* Says whether a field receives the text, whether it has more lines, and where its caret is. The
   windows of an input method and the keyboard of a phone come next to it. */
void foundation_window_write(uint64_t handle, bool writes, bool lines, float x, float y,
                             float height) {
    window* self = window_from(handle);
    const float zoom = window_zoom(self);
    const SDL_Rect caret = {(int)(x * zoom), (int)(y * zoom), 2, (int)(height * zoom)};
    if (writes && (!self->writes || SDL_memcmp(&caret, &self->caret, sizeof caret) != 0))
        SDL_SetTextInputArea(self->window, &caret, 0);
    self->caret = caret;
    if (writes == self->writes && (!writes || lines == self->lines))
        return;
    self->writes = writes;
    self->lines = lines;
    SDL_StopTextInput(self->window);
    if (!writes)
        return;
    const SDL_PropertiesID wishes = SDL_CreateProperties();
    SDL_SetBooleanProperty(wishes, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, lines);
    SDL_StartTextInputWithProperties(self->window, wishes);
    SDL_DestroyProperties(wishes);
}

/* Whether a screen reader wants to know the components of the window. */
bool foundation_window_listens(uint64_t handle) {
    return reader_listens(window_from(handle)->reader);
}

void foundation_window_read(uint64_t handle) {
    reader_begin(window_from(handle)->reader);
}

void foundation_window_read_one(uint64_t handle, int32_t element, int32_t parent, int32_t reads,
                                uint32_t flags, const fdn_string* name, const fdn_string* value,
                                float x, float y, float width, float height, int32_t low,
                                int32_t high, int32_t now, int32_t at, int32_t of) {
    const float zoom = window_zoom(window_from(handle));
    const reads_node node = {.element = element, .parent = parent, .reads = (enum reads)reads,
                             .flags = flags, .x = x * zoom, .y = y * zoom, .width = width * zoom,
                             .height = height * zoom,
                             .low = low, .high = high, .now = now, .at = at, .of = of};
    reader_add(window_from(handle)->reader, &node, name->data, name->length, value->data,
               value->length);
}

/* What explains the component of the last call. */
void foundation_window_read_help(uint64_t handle, const fdn_string* help) {
    reader_help(window_from(handle)->reader, help->data, help->length);
}

/* Where a character, a word or a line of the field that somebody writes in ends: 0, 1 or 2. */
void foundation_window_read_break(uint64_t handle, int32_t unit, uint64_t end) {
    reader_break(window_from(handle)->reader, (enum reads_unit)unit, (size_t)end);
}

void foundation_window_read_end(uint64_t handle, int32_t field, uint64_t caret, uint64_t anchor) {
    reader_end(window_from(handle)->reader, field, (size_t)caret, (size_t)anchor);
}

/* The arrow is 0, the hand 1, the line of a text 2 and two arrows to the sides 3. */
void foundation_window_cursor(uint64_t handle, int32_t cursor) {
    static const SDL_SystemCursor names[] = {SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_POINTER,
                                             SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_EW_RESIZE};
    window* self = window_from(handle);
    if (cursor == self->cursor || cursor < 0 || cursor > 3)
        return;
    self->cursor = cursor;
    if (self->cursors[cursor] == NULL)
        self->cursors[cursor] = SDL_CreateSystemCursor(names[cursor]);
    if (self->cursors[cursor] != NULL)
        SDL_SetCursor(self->cursors[cursor]);
}

void foundation_window_copy(const fdn_string* text) {
    char* words = SDL_strndup(text->data, text->length);
    if (words != NULL)
        SDL_SetClipboardText(words);
    SDL_free(words);
}

fdn_string foundation_window_paste(void) {
    char* words = SDL_GetClipboardText();
    const fdn_string copy = window_string(words);
    SDL_free(words);
    return copy;
}

/* The text of a small file, or nothing when it cannot be read. */
fdn_string foundation_window_load(const fdn_string* path) {
    char* name = SDL_strndup(path->data, path->length);
    char* words = NULL;
    SDL_PathInfo info;
    if (name != NULL && SDL_GetPathInfo(name, &info) && info.type == SDL_PATHTYPE_FILE &&
        info.size <= 65536)
        words = SDL_LoadFile(name, NULL);
    const fdn_string copy = window_string(words);
    SDL_free(words);
    SDL_free(name);
    return copy;
}

/* Writes a file. Who reads it at the same time finds the text before or the new one. */
bool foundation_window_store(const fdn_string* path, const fdn_string* text) {
    char* name = SDL_strndup(path->data, path->length);
    char* fresh = NULL;
    bool done = name != NULL && SDL_asprintf(&fresh, "%s.new", name) >= 0;
    if (done) {
        done = SDL_SaveFile(fresh, text->data, text->length) && SDL_RenamePath(fresh, name);
        if (!done)
            SDL_RemovePath(fresh);
    }
    SDL_free(fresh);
    SDL_free(name);
    return done;
}

float foundation_window_measure(const fdn_string* text, float size, int32_t weight, bool mono,
                                float spacing) {
    return paint_measure(text->data, text->length, size, weight, mono, spacing);
}

void foundation_window_begin(uint64_t handle, float scale) {
    window* self = window_from(handle);
    if (self->window != NULL)
        scale = SDL_GetWindowPixelDensity(self->window) * window_zoom(self);
    paint_begin(&self->paint, scale);
}

void foundation_window_box(uint64_t handle, float x, float y, float width, float height,
                           float radius, float round, float cut, float lean, float sheen_x,
                           float sheen_y, float sheen_at, float light_x, float light_y,
                           float light, float ring, uint32_t color, uint32_t fold,
                           uint32_t sheen) {
    const float place[15] = {x,       y,        width,   height,  radius, round, cut, lean,
                             sheen_x, sheen_y, sheen_at, light_x, light_y, light, ring};
    paint_box(&window_from(handle)->paint, place, color, fold, sheen);
}

void foundation_window_clip(uint64_t handle, float x, float y, float width, float height) {
    paint_clip(&window_from(handle)->paint, x, y, width, height);
}

void foundation_window_quad(uint64_t handle, float x1, float y1, float x2, float y2, float x3,
                            float y3, float x4, float y4, uint32_t color) {
    const float corners[8] = {x1, y1, x2, y2, x3, y3, x4, y4};
    paint_quad(&window_from(handle)->paint, corners, color);
}

void foundation_window_text(uint64_t handle, const fdn_string* text, float x, float y, float width,
                            float height, float size, int32_t weight, bool mono, float spacing,
                            float lean, float shift, bool clip, bool left, uint32_t color) {
    const paint_text style = {.x = x, .y = y, .width = width, .height = height, .size = size,
                              .spacing = spacing, .lean = lean, .shift = shift, .weight = weight,
                              .mono = mono, .clip = clip, .right_to_left = left};
    paint_words(&window_from(handle)->paint, &style, text->data, text->length, color);
}

/* Brings the letters and the shapes to the memory of the graphics card. */
static bool window_send(window* self, SDL_GPUCommandBuffer* commands) {
    const Uint32 atlas = PAINT_ATLAS_SIZE * PAINT_ATLAS_SIZE;
    const Uint32 size = (Uint32)(self->paint.count * sizeof(paint_shape));
    const Uint32 letters = self->paint.atlas_changed ? atlas : 0;
    if (self->room < size || self->moving == NULL) {
        Uint32 room = self->room < 16384 ? 16384 : self->room;
        while (room < size)
            room *= 2;
        SDL_ReleaseGPUBuffer(self->device, self->shapes);
        SDL_ReleaseGPUTransferBuffer(self->device, self->moving);
        self->shapes = SDL_CreateGPUBuffer(
            self->device,
            &(SDL_GPUBufferCreateInfo){.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = room});
        self->moving = SDL_CreateGPUTransferBuffer(
            self->device, &(SDL_GPUTransferBufferCreateInfo){
                              .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = room + atlas});
        self->room = room;
    }
    if (self->shapes == NULL || self->moving == NULL) {
        self->room = 0;
        return false;
    }
    if (size + letters == 0)
        return true;
    Uint8* bytes = SDL_MapGPUTransferBuffer(self->device, self->moving, true);
    if (bytes == NULL)
        return false;
    if (letters != 0)
        SDL_memcpy(bytes, self->paint.atlas, letters);
    if (size != 0)
        SDL_memcpy(bytes + atlas, self->paint.shapes, size);
    SDL_UnmapGPUTransferBuffer(self->device, self->moving);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
    if (letters != 0)
        SDL_UploadToGPUTexture(
            pass,
            &(SDL_GPUTextureTransferInfo){.transfer_buffer = self->moving,
                                          .pixels_per_row = PAINT_ATLAS_SIZE,
                                          .rows_per_layer = PAINT_ATLAS_SIZE},
            &(SDL_GPUTextureRegion){
                .texture = self->letters, .w = PAINT_ATLAS_SIZE, .h = PAINT_ATLAS_SIZE, .d = 1},
            true);
    if (size != 0)
        SDL_UploadToGPUBuffer(
            pass, &(SDL_GPUTransferBufferLocation){.transfer_buffer = self->moving, .offset = atlas},
            &(SDL_GPUBufferRegion){.buffer = self->shapes, .size = size}, true);
    SDL_EndGPUCopyPass(pass);
    self->paint.atlas_changed = false;
    return true;
}

static void window_draw(window* self, SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
                        Uint32 width, Uint32 height, uint32_t color) {
    const float size[4] = {(float)width, (float)height, 0, 0};
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(
        commands,
        &(SDL_GPUColorTargetInfo){
            .texture = target,
            .clear_color = {(float)(color & 255) / 255.0f, (float)(color >> 8 & 255) / 255.0f,
                            (float)(color >> 16 & 255) / 255.0f, 1},
            .load_op = SDL_GPU_LOADOP_CLEAR,
            .store_op = SDL_GPU_STOREOP_STORE,
        },
        1, NULL);
    if (self->paint.count != 0) {
        SDL_PushGPUVertexUniformData(commands, 0, size, sizeof size);
        SDL_BindGPUGraphicsPipeline(pass, self->pipeline);
        SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){.buffer = self->shapes}, 1);
        SDL_BindGPUFragmentSamplers(
            pass, 0,
            &(SDL_GPUTextureSamplerBinding){.texture = self->letters, .sampler = self->sampler}, 1);
        const Uint32 all = (Uint32)self->paint.count;
        const Uint32 before = self->paint.part_count == 0 ? all : self->paint.parts[0].first;
        if (before != 0)
            SDL_DrawGPUPrimitives(pass, 6, before, 0, 0);
        for (size_t i = 0; i < self->paint.part_count; i++) {
            const paint_part* part = &self->paint.parts[i];
            const Uint32 many = paint_part_size(&self->paint, i);
            SDL_Rect area = {0, 0, (int)width, (int)height};
            /* A system can refuse an area that goes over the target. */
            if (part->width >= 0)
                area = (SDL_Rect){SDL_min(part->x, area.w), SDL_min(part->y, area.h),
                                  SDL_clamp((int)width - part->x, 0, part->width),
                                  SDL_clamp((int)height - part->y, 0, part->height)};
            if (many == 0 || area.w == 0 || area.h == 0)
                continue;
            SDL_SetGPUScissor(pass, &area);
            SDL_DrawGPUPrimitives(pass, 6, many, 0, part->first);
        }
    }
    SDL_EndGPURenderPass(pass);
}

/* Shows the shapes on the window. Returns 1 when the room for letters was full: the caller begins
   once more, and the letters that it needs now get all the room. */
int32_t foundation_window_show(uint64_t handle, uint32_t color, bool last) {
    window* self = window_from(handle);
    SDL_GPUTexture* target = NULL;
    Uint32 width = 0, height = 0;
    if (self->paint.atlas_full && !last)
        return 1;
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(self->device);
    if (commands == NULL)
        return -1;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, self->window, &target, &width, &height)) {
        SDL_CancelGPUCommandBuffer(commands);
        return -1;
    }
    /* A minimized window has nothing to draw on, and nothing to wait for either. */
    if (target == NULL)
        SDL_Delay(16);
    bool ready = target == NULL || window_send(self, commands);
    if (target != NULL && ready)
        window_draw(self, commands, target, width, height, color);
    return SDL_SubmitGPUCommandBuffer(commands) && ready ? 0 : -1;
}

/* Writes the shapes to a PNG file, without a window. */
int32_t foundation_window_save(uint64_t handle, const fdn_string* path, int32_t width,
                               int32_t height, uint32_t color, bool last) {
    window* self = window_from(handle);
    const Uint32 wide = (Uint32)width, high = (Uint32)height;
    if (width <= 0 || height <= 0)
        return -1;
    if (self->paint.atlas_full && !last)
        return 1;
    bool saved = false;
    char* name = SDL_strndup(path->data, path->length);
    SDL_GPUTexture* target = SDL_CreateGPUTexture(
        self->device, &(SDL_GPUTextureCreateInfo){.type = SDL_GPU_TEXTURETYPE_2D,
                                                  .format = self->format,
                                                  .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                                  .width = wide,
                                                  .height = high,
                                                  .layer_count_or_depth = 1,
                                                  .num_levels = 1});
    SDL_GPUTransferBuffer* back = SDL_CreateGPUTransferBuffer(
        self->device, &(SDL_GPUTransferBufferCreateInfo){
                          .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = wide * high * 4});
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(self->device);
    if (name != NULL && target != NULL && back != NULL && commands != NULL &&
        window_send(self, commands)) {
        window_draw(self, commands, target, wide, high, color);
        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
        SDL_DownloadFromGPUTexture(
            pass, &(SDL_GPUTextureRegion){.texture = target, .w = wide, .h = high, .d = 1},
            &(SDL_GPUTextureTransferInfo){.transfer_buffer = back});
        SDL_EndGPUCopyPass(pass);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        commands = NULL;
        if (fence != NULL && SDL_WaitForGPUFences(self->device, true, &fence, 1)) {
            void* pixels = SDL_MapGPUTransferBuffer(self->device, back, false);
            SDL_Surface* surface =
                pixels == NULL ? NULL
                               : SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32,
                                                       pixels, width * 4);
            SDL_Surface* plain =
                surface == NULL ? NULL : SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGB24);
            saved = plain != NULL && SDL_SavePNG(plain, name);
            SDL_DestroySurface(plain);
            SDL_DestroySurface(surface);
            if (pixels != NULL)
                SDL_UnmapGPUTransferBuffer(self->device, back);
        }
        SDL_ReleaseGPUFence(self->device, fence);
    }
    if (commands != NULL)
        SDL_SubmitGPUCommandBuffer(commands);
    SDL_ReleaseGPUTransferBuffer(self->device, back);
    SDL_ReleaseGPUTexture(self->device, target);
    SDL_free(name);
    return saved ? 0 : -1;
}
