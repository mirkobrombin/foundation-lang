/* usage: picture_test WANTED FOUND [BLOCK]
   Compares two PNG pictures. Systems round letters and edges in their own way, so a few pixels may be
   different. When other programs draw the letters all their edges are, so with BLOCK the test compares
   the mean colors of squares of that size, and none of them may be far from the other. */
#include <SDL3/SDL.h>

static SDL_Surface* load(const char* path) {
    SDL_Surface* read = SDL_LoadPNG(path);
    SDL_Surface* plain = read == NULL ? NULL : SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGB24);
    SDL_DestroySurface(read);
    if (plain == NULL)
        SDL_Log("%s: %s", path, SDL_GetError());
    return plain;
}

static int far_blocks(const SDL_Surface* wanted, const SDL_Surface* found, int size) {
    int far = 0;
    for (int y = 0; y + size <= wanted->h; y += size)
        for (int x = 0; x + size <= wanted->w; x += size) {
            int sums[3] = {0}, most = 0;
            for (int at = 0; at < size * size * 3; at++) {
                const int place = (y + at / (size * 3)) * wanted->pitch + x * 3 + at % (size * 3);
                sums[at % 3] += ((const Uint8*)wanted->pixels)[place] -
                                ((const Uint8*)found->pixels)[place];
            }
            for (int part = 0; part < 3; part++)
                most = SDL_max(most, SDL_abs(sums[part]) / (size * size));
            if (most > 48) {
                SDL_Log("the pictures are different at %d, %d", x, y);
                far++;
            }
        }
    return far;
}

int main(int count, char** names) {
    if (count != 3 && count != 4)
        return 2;
    SDL_Surface* wanted = load(names[1]);
    SDL_Surface* found = load(names[2]);
    if (wanted == NULL || found == NULL)
        return 1;
    if (wanted->w != found->w || wanted->h != found->h) {
        SDL_Log("the pictures have different sizes");
        return 1;
    }
    if (count == 4)
        return far_blocks(wanted, found, SDL_max(1, SDL_atoi(names[3]))) == 0 ? 0 : 1;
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
