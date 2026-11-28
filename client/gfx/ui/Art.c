#include "Art.h"
#include <string.h>
#include <stdlib.h>

/* Index 0 is transparent. The rest are taken from the colours the game's
 * hand-drawn tiles and sprites already use (outlines, grass, bricks, water,
 * skin, shirts...) plus ramps to fill the gaps. */
const Uint32 artPalette[ART_COLORS] = {
    0x000000,
    /* greys */
    0x000000, 0x191919, 0x333333, 0x4c4c4c, 0x666666, 0x808080, 0x999999, 0xb3b3b3, 0xcccccc, 0xe6e6e6, 0xffffff,
    /* reds and pinks */
    0x3a0000, 0x800002, 0x8e0003, 0xc0101a, 0xfb0207, 0xff6b6b, 0xffb3b3,
    /* browns and oranges */
    0x2a1a10, 0x3d2108, 0x5d3007, 0x804003, 0xa0601a, 0xc08040, 0xff8c1a, 0xffc080,
    /* skin */
    0xfecc66, 0xe0a060, 0x8a5a2b,
    /* yellows */
    0x808004, 0xb0a020, 0xffff0a, 0xfff3a0,
    /* greens */
    0x0c1800, 0x0e6f01, 0x118002, 0x408002, 0x3e7d01, 0x60c020, 0x9be060, 0x118040, 0x2a5a2a, 0x4af626,
    /* blues */
    0x102040, 0x000080, 0x074080, 0x0000ff, 0x0f80ff, 0x4aa0ff, 0x21ffff, 0xa0f0ff,
    /* purples */
    0x400080, 0x6020a0, 0x9050d0, 0xc8a0ff, 0x802050, 0xff40a0, 0xffa0d0,
    /* sand and stone */
    0x704828, 0xd0b080, 0xf0e0b0, 0x607080, 0xa0b0c0,
};

int art_index(char c) {
    const char* p = strchr(ART_ALPHABET, c);
    return (p == NULL || c == '\0') ? -1 : (int)(p - ART_ALPHABET);
}

char art_char(int index) {
    return (index >= 0 && index < ART_COLORS) ? ART_ALPHABET[index] : '0';
}

int art_valid(const char* art) {
    if (art == NULL || strlen(art) != ART_LEN)
        return 0;
    for (int i = 0; i < ART_LEN; i++) {
        if (art_index(art[i]) < 0)
            return 0;
    }
    return 1;
}

SDL_Texture* art_texture(SDL_Renderer* r, const char* art) {
    if (!art_valid(art))
        return NULL;
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, ART_SIZE, ART_SIZE, 32, SDL_PIXELFORMAT_RGBA8888);
    if (s == NULL)
        return NULL;
    Uint32* px = (Uint32*)s->pixels;
    int pitch = s->pitch / 4;
    for (int i = 0; i < ART_LEN; i++) {
        int c = art_index(art[i]);
        px[(i / ART_SIZE) * pitch + (i % ART_SIZE)] = c <= 0 ? 0 : ((artPalette[c] << 8) | 0xff);
    }
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    if (t)
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

Uint32 art_averageColor(const char* art) {
    long r = 0, g = 0, b = 0, n = 0;
    for (int i = 0; art && art[i] && i < ART_LEN; i++) {
        int c = art_index(art[i]);
        if (c <= 0)
            continue;
        r += (artPalette[c] >> 16) & 255;
        g += (artPalette[c] >> 8) & 255;
        b += artPalette[c] & 255;
        n++;
    }
    if (n == 0)
        return 0x00000000;
    return ((Uint32)(r / n) << 24) | ((Uint32)(g / n) << 16) | ((Uint32)(b / n) << 8) | 0xff;
}

static Uint32 pixelAt(SDL_Surface* s, int x, int y, Uint8* a) {
    Uint8* p = (Uint8*)s->pixels + y * s->pitch + x * s->format->BytesPerPixel;
    Uint32 v = 0;
    memcpy(&v, p, s->format->BytesPerPixel > 4 ? 4 : s->format->BytesPerPixel);
    Uint8 r, g, b;
    SDL_GetRGBA(v, s->format, &r, &g, &b, a);
    return ((Uint32)r << 16) | ((Uint32)g << 8) | b;
}

Uint32 surface_averageColor(SDL_Surface* s) {
    if (s == NULL)
        return 0;
    long r = 0, g = 0, b = 0, n = 0;
    SDL_LockSurface(s);
    for (int y = 0; y < s->h; y++) {
        for (int x = 0; x < s->w; x++) {
            Uint8 a;
            Uint32 c = pixelAt(s, x, y, &a);
            if (a < 128)
                continue;
            r += (c >> 16) & 255;
            g += (c >> 8) & 255;
            b += c & 255;
            n++;
        }
    }
    SDL_UnlockSurface(s);
    if (n == 0)
        return 0;
    return ((Uint32)(r / n) << 24) | ((Uint32)(g / n) << 16) | ((Uint32)(b / n) << 8) | 0xff;
}

void art_fromSurface(SDL_Surface* s, char* out) {
    memset(out, '0', ART_LEN);
    out[ART_LEN] = '\0';
    if (s == NULL || s->w <= 0 || s->h <= 0)
        return;
    SDL_LockSurface(s);
    for (int y = 0; y < ART_SIZE; y++) {
        for (int x = 0; x < ART_SIZE; x++) {
            Uint8 a;
            Uint32 c = pixelAt(s, x * s->w / ART_SIZE, y * s->h / ART_SIZE, &a);
            if (a < 128)
                continue;
            int best = 1;
            long bestD = -1;
            for (int i = 1; i < ART_COLORS; i++) {
                long dr = (long)((c >> 16) & 255) - ((artPalette[i] >> 16) & 255);
                long dg = (long)((c >> 8) & 255) - ((artPalette[i] >> 8) & 255);
                long db = (long)(c & 255) - (artPalette[i] & 255);
                long d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
                if (bestD < 0 || d < bestD) {
                    bestD = d;
                    best = i;
                }
            }
            out[y * ART_SIZE + x] = art_char(best);
        }
    }
    SDL_UnlockSurface(s);
}
