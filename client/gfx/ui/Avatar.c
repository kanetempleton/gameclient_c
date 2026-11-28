#include "Avatar.h"
#include "Art.h"
#include "UI.h"
#include "AvatarParts.h"
#include <string.h>
#include <stdlib.h>

int avatar_numHair(void) { return AV_NUM_HAIR; }
int avatar_numShirts(void) { return AV_NUM_SHIRTS; }
int avatar_numLegs(void) { return AV_NUM_LEGS; }
int avatar_numSkins(void) { return AV_NUM_SKIN; }
const char* avatar_hairName(int i) { return (i >= 0 && i < AV_NUM_HAIR) ? AV_HAIR_NAMES[i] : "?"; }
const char* avatar_shirtName(int i) { return (i >= 0 && i < AV_NUM_SHIRTS) ? AV_SHIRT_NAMES[i] : "?"; }
const char* avatar_legsName(int i) { return (i >= 0 && i < AV_NUM_LEGS) ? AV_LEGS_NAMES[i] : "?"; }
Uint32 avatar_skinColor(int i) { return (i >= 0 && i < AV_NUM_SKIN) ? AV_SKIN[i] : AV_SKIN[0]; }

int look_parse(const char* code, Look* l) {
    if (code == NULL || strlen(code) != LOOK_LEN)
        return 0;
    int v[LOOK_LEN];
    for (int i = 0; i < LOOK_LEN; i++) {
        v[i] = art_index(code[i]);
        if (v[i] < 0)
            return 0;
    }
    if (v[0] > 1 || v[1] >= AV_NUM_HAIR || v[2] >= AV_NUM_SHIRTS || v[3] >= AV_NUM_LEGS || v[4] >= AV_NUM_SKIN)
        return 0;
    for (int i = 5; i < LOOK_LEN; i++) {
        if (v[i] < 1)
            return 0;
    }
    l->gender = v[0]; l->hair = v[1]; l->shirt = v[2]; l->legs = v[3]; l->skin = v[4];
    l->hairColor = v[5]; l->shirtColor = v[6]; l->legsColor = v[7]; l->shoesColor = v[8];
    return 1;
}

void look_encode(const Look* l, char* out) {
    int v[LOOK_LEN] = {l->gender, l->hair, l->shirt, l->legs, l->skin,
                       l->hairColor, l->shirtColor, l->legsColor, l->shoesColor};
    for (int i = 0; i < LOOK_LEN; i++)
        out[i] = art_char(v[i]);
    out[LOOK_LEN] = '\0';
}

static void overlay(char g[32][33], const char** layer) {
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            if (layer[y][x] != '.')
                g[y][x] = layer[y][x];
        }
    }
}

static SDL_Texture* build(const Look* l) {
    char g[32][33];
    for (int y = 0; y < 32; y++)
        memcpy(g[y], AV_BODY[y], 33);
    if (l->gender == 1)
        overlay(g, AV_FEMALE);
    overlay(g, AV_LEGS[l->legs]);
    overlay(g, AV_SHIRTS[l->shirt]);
    overlay(g, AV_HAIRS[l->hair]);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 32, 32, 32, SDL_PIXELFORMAT_RGBA8888);
    if (s == NULL)
        return NULL;
    Uint32* px = (Uint32*)s->pixels;
    int pitch = s->pitch / 4;
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            Uint32 c;
            switch (g[y][x]) {
                case 'A': c = 0x000000; break;
                case 'S': c = avatar_skinColor(l->skin); break;
                case 'H': c = artPalette[l->hairColor]; break;
                case 'T': c = artPalette[l->shirtColor]; break;
                case 'W': c = 0xe6e6e6; break;
                case 'L': c = artPalette[l->legsColor]; break;
                case 'F': c = artPalette[l->shoesColor]; break;
                case 'M': c = 0xc0101a; break;
                default: px[y * pitch + x] = 0; continue;
            }
            px[y * pitch + x] = (c << 8) | 0xff;
        }
    }
    SDL_Texture* t = SDL_CreateTextureFromSurface(uiRenderer, s);
    SDL_FreeSurface(s);
    if (t)
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

#define AV_CACHE 48
static struct { char code[LOOK_LEN + 1]; SDL_Texture* tex; int used; } cache[AV_CACHE];
static int tick = 0;

SDL_Texture* avatar_texture(const char* code) {
    Look l;
    if (!look_parse(code, &l)) {
        code = DEFAULT_LOOK;
        look_parse(code, &l);
    }
    int oldest = 0;
    for (int i = 0; i < AV_CACHE; i++) {
        if (cache[i].tex && strcmp(cache[i].code, code) == 0) {
            cache[i].used = ++tick;
            return cache[i].tex;
        }
        if (cache[i].used < cache[oldest].used)
            oldest = i;
    }
    if (cache[oldest].tex)
        SDL_DestroyTexture(cache[oldest].tex);
    cache[oldest].tex = build(&l);
    strcpy(cache[oldest].code, code);
    cache[oldest].used = ++tick;
    return cache[oldest].tex;
}
