#include "foundation/freestanding.h"
#include "snowfight.h"

#define WIDTH 1280
#define HEIGHT 1280

static fdn_context context = FDN_CONTEXT_INIT;
static _Alignas(16) unsigned char heap[4096];
static snowfight_Game game;
static uint32_t pixels[WIDTH * HEIGHT], space[WIDTH * HEIGHT];
static uint32_t ground[768 * 768], walls[6 * 96 * 64], sprites[21 * 192 * 192], fade[HEIGHT], sky[2048 * 512];
static float light[192 * 192 * 3];
static int32_t way[576 * 2];
static double timers[576];
static float roof[192 * 192];
static int32_t far[HEIGHT];
static snowfight_Store store = {pixels, space, ground, walls, sprites, sky, light, way, timers, roof, far, fade, 640, 360};

fdn_context *fdn_hook_context(void) { return &context; }
void *fdn_hook_alloc(size_t size) { return size <= sizeof heap ? heap : 0; }
void fdn_hook_free(void *value) { (void)value; }
_Noreturn void fdn_hook_panic(fdn_string message, const fdn_panic_location *location) {
    (void)message;
    (void)location;
    __builtin_trap();
}
double sqrt(double value) { return __builtin_sqrt(value); }
double floor(double value) { return __builtin_floor(value); }
__attribute__((export_name("pixels"))) uint32_t *shared_pixels(void) { return pixels; }
__attribute__((export_name("start"))) void start(void) {
    snow_prepare(&store);
    snow_restart(&game, &store, 0);
}
__attribute__((export_name("restart"))) void restart(int phase) { snow_restart(&game, &store, phase); }
__attribute__((export_name("size"))) void size(int w, int h) {
    store.W = w < 64 ? 64 : w > WIDTH ? WIDTH : w;
    store.H = h < 64 ? 64 : h > HEIGHT ? HEIGHT : h;
}
__attribute__((export_name("frame"))) void frame(double seconds, double x, double y, double turn, double look, int buttons) {
    snow_frame(&game, &store, seconds, x, y, turn, look, buttons);
}
__attribute__((export_name("value"))) double value(int which) {
    switch (which) {
    case 0: return game.Phase;
    case 1: return game.Event;
    case 2: return game.Score;
    case 3: return game.Life;
    case 4: return game.Combo;
    case 5: return game.Wave;
    case 6: return game.Downs;
    case 7: return game.Heads;
    case 8: return game.Thrown;
    case 9: return game.Landed;
    case 10: return game.Best;
    case 11: return game.Fast;
    case 12: return game.Hold;
    case 13: return game.Alive + game.Coming;
    case 14: return game.X;
    case 15: return game.Y;
    case 16: return game.Yaw;
    default: return game.Clock;
    }
}
/* The nearest snowman, for the test that plays by itself. */
__attribute__((export_name("foe"))) double foe(int which, int field) {
    snowfight_Foe *one = &game.Foes[which];
    return field == 0 ? one->Mode : field == 1 ? one->X : one->Y;
}
