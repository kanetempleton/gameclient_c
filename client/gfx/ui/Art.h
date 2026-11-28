#ifndef H_ART
#define H_ART
/* Player-made pixel art: 32x32 pixels, each one character from ART_ALPHABET
 * naming a colour in the shared 64-colour palette (index 0 = transparent).
 * 1024 characters per picture, which fits easily in one network message. */
#include "SDL2/SDL.h"

#define ART_SIZE 32
#define ART_LEN (ART_SIZE * ART_SIZE)
#define ART_COLORS 64
#define ART_ALPHABET "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_"

extern const Uint32 artPalette[ART_COLORS];   /* 0xRRGGBB (index 0 unused) */

int art_valid(const char* art);
int art_index(char c);                          /* -1 if not in the alphabet */
char art_char(int index);
SDL_Texture* art_texture(SDL_Renderer* r, const char* art);
Uint32 art_averageColor(const char* art);       /* 0xRRGGBBAA */
Uint32 surface_averageColor(SDL_Surface* s);    /* 0xRRGGBBAA */
/* converts any image to art using the nearest palette colours */
void art_fromSurface(SDL_Surface* s, char* out);
#endif
