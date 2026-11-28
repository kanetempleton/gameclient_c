#ifndef H_AVATAR
#define H_AVATAR
/* Player characters: a 9-character "look" code describes body, hair,
 * shirt, legs and their colours; the sprite is built from pixel layers
 * (AvatarParts.h) and cached. */
#include "SDL2/SDL.h"

#define LOOK_LEN 9
#define DEFAULT_LOOK "00000kuL4"   /* the original 2019 player sprite */

typedef struct {
    int gender;      /* 0 male, 1 female */
    int hair, shirt, legs;
    int skin;        /* index into the skin tones */
    int hairColor, shirtColor, legsColor, shoesColor;   /* palette indices 1..63 */
} Look;

int look_parse(const char* code, Look* out);   /* 1 if valid */
void look_encode(const Look* l, char* out);    /* LOOK_LEN+1 bytes */
SDL_Texture* avatar_texture(const char* code); /* never NULL */
int avatar_numHair(void);
int avatar_numShirts(void);
int avatar_numLegs(void);
int avatar_numSkins(void);
const char* avatar_hairName(int i);
const char* avatar_shirtName(int i);
const char* avatar_legsName(int i);
Uint32 avatar_skinColor(int i);                /* 0xRRGGBB */
#endif
