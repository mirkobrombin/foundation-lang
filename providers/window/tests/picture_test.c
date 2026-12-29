/* Compares two PNG pictures. Systems round letters and edges in their own way, so a few pixels may
   be different. */
#include <SDL3/SDL.h>

static SDL_Surface* load(const char* path) {
    SDL_Surface* read = SDL_LoadPNG(path);
    SDL_Surface* plain = read == NULL ? NULL : SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGB24);
    SDL_DestroySurface(read);
    if (plain == NULL)
        SDL_Log("%s: %s", path, SDL_GetError());
    return plain;
}

int main(int count, char** names) {
    if (count != 3)
        return 2;
    SDL_Surface* wanted = load(names[1]);
    SDL_Surface* found = load(names[2]);
    if (wanted == NULL || found == NULL)
        return 1;
    if (wanted->w != found->w || wanted->h != found->h) {
        SDL_Log("the pictures have different sizes");
        return 1;
    }
    int different = 0;
    for (int y = 0; y < wanted->h; y++) {
        const Uint8* a = (const Uint8*)wanted->pixels + y * wanted->pitch;
        const Uint8* b = (const Uint8*)found->pixels + y * found->pitch;
        for (int x = 0; x < wanted->w; x++) {
            int most = 0;
            for (int part = 0; part < 3; part++) {
                const int away = SDL_abs(a[x * 3 + part] - b[x * 3 + part]);
                most = SDL_max(most, away);
            }
            different += most > 40;
        }
    }
    const double share = 100.0 * different / ((double)wanted->w * wanted->h);
    SDL_Log("%d pixels are different, %.3f%% of the picture", different, share);
    SDL_DestroySurface(wanted);
    SDL_DestroySurface(found);
    return share <= 0.3 ? 0 : 1;
}
