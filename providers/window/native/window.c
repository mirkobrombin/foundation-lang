/* Windows of Foundation UI on SDL 3 and its GPU interface: Vulkan on Linux and Windows, Metal on macOS. */
#include <SDL3/SDL.h>
#include <foundation/runtime.h>

#include "paint.h"
#include "shaders.inc"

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
    char text[64];
} window;

static window* window_from(uint64_t handle) {
    return (window*)(uintptr_t)handle;
}

static void window_free(window* self) {
    if (self == NULL)
        return;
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
    paint_close(&self->paint);
    SDL_free(self);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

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
        return NULL;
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
    SDL_GPUVertexAttribute attributes[6];
    for (Uint32 i = 0; i < 6; i++)
        attributes[i] = (SDL_GPUVertexAttribute){
            .location = i,
            .buffer_slot = 0,
            .format = i < 3 ? SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4
                            : SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
            .offset = i < 3 ? i * 16 : 48 + (i - 3) * 4,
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
                        .vertex_input_state = {&buffer, 1, attributes, 6},
                        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
                        .target_info = {.color_target_descriptions = &target,
                                        .num_color_targets = 1},
                    });
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    return pipeline;
}

static bool window_prepare(window* self, const char* title, int width, int height, bool hidden) {
    self->device =
        SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, false, NULL);
    if (self->device == NULL)
        return false;
    self->format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    if (!hidden) {
        self->window = SDL_CreateWindow(
            title, width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (self->window == NULL || !SDL_ClaimWindowForGPUDevice(self->device, self->window))
            return false;
        self->format = SDL_GetGPUSwapchainTextureFormat(self->device, self->window);
        SDL_StartTextInput(self->window);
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
    /* A picture needs no screen, so it works where there is none. */
    if (hidden && !SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetHint(SDL_HINT_VIDEO_DRIVER) == NULL)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        return -1;
    window* self = SDL_calloc(1, sizeof *self);
    char* name = SDL_strndup(title->data, title->length);
    bool ready = self != NULL && name != NULL && window_prepare(self, name, width, height, hidden);
    SDL_free(name);
    if (!ready) {
        if (self != NULL)
            window_free(self);
        else
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return -1;
    }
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
    *width = wide;
    *height = high;
}

/* The names that a page gives to the keys. */
static const char* window_key(SDL_Keycode key) {
    switch (key) {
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
    default:
        return SDL_GetKeyName(key);
    }
}

/* Waits for something to happen, at most for some milliseconds, or for ever below zero. */
int32_t foundation_window_next(uint64_t handle, int32_t milliseconds, float* x, float* y) {
    window* self = window_from(handle);
    SDL_Event event;
    self->text[0] = 0;
    if (!SDL_WaitEventTimeout(&event, milliseconds))
        return WINDOW_NOTHING;
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return WINDOW_CLOSE;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button != SDL_BUTTON_LEFT)
            return WINDOW_NOTHING;
        *x = event.button.x;
        *y = event.button.y;
        return event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? WINDOW_DOWN : WINDOW_UP;
    case SDL_EVENT_MOUSE_MOTION:
        *x = event.motion.x;
        *y = event.motion.y;
        return WINDOW_MOVE;
    case SDL_EVENT_MOUSE_WHEEL:
        *x = event.wheel.x;
        *y = event.wheel.y;
        return WINDOW_WHEEL;
    case SDL_EVENT_TEXT_INPUT:
        SDL_strlcpy(self->text, event.text.text, sizeof self->text);
        return WINDOW_TEXT;
    case SDL_EVENT_KEY_DOWN:
        SDL_strlcpy(self->text, window_key(event.key.key), sizeof self->text);
        return WINDOW_KEY;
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

/* The text or the name of the key of the last event. */
fdn_string foundation_window_words(uint64_t handle) {
    window* self = window_from(handle);
    return foundation_runtime_string_copy(
        &(fdn_string){self->text, SDL_strlen(self->text), 0});
}

float foundation_window_measure(const fdn_string* text, float size, int32_t weight, bool mono,
                                float spacing) {
    return paint_measure(text->data, text->length, size, weight, mono, spacing);
}

void foundation_window_begin(uint64_t handle, float scale) {
    window* self = window_from(handle);
    if (self->window != NULL)
        scale = SDL_GetWindowPixelDensity(self->window);
    paint_begin(&self->paint, scale);
}

void foundation_window_box(uint64_t handle, float x, float y, float width, float height,
                           float radius, float round, float cut, float lean, uint32_t color,
                           uint32_t fold, uint32_t sheen) {
    const float place[8] = {x, y, width, height, radius, round, cut, lean};
    paint_box(&window_from(handle)->paint, place, color, fold, sheen);
}

void foundation_window_quad(uint64_t handle, float x1, float y1, float x2, float y2, float x3,
                            float y3, float x4, float y4, uint32_t color) {
    const float corners[8] = {x1, y1, x2, y2, x3, y3, x4, y4};
    paint_quad(&window_from(handle)->paint, corners, color);
}

void foundation_window_text(uint64_t handle, const fdn_string* text, float x, float y, float width,
                            float height, float size, int32_t weight, bool mono, float spacing,
                            float lean, float shift, bool clip, uint32_t color) {
    const paint_text style = {.x = x, .y = y, .width = width, .height = height, .size = size,
                              .spacing = spacing, .lean = lean, .shift = shift, .weight = weight,
                              .mono = mono, .clip = clip};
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
        SDL_DrawGPUPrimitives(pass, 6, (Uint32)self->paint.count, 0, 0);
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
    /* A minimized window has nothing to draw on. */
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
