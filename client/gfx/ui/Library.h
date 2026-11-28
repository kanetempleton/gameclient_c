#ifndef H_LIBRARY
#define H_LIBRARY
/* The client's copy of the server's tile and NPC libraries, plus the
 * textures used to draw them. Built-in tiles and NPCs come from PNGs in
 * data/assets; player-made ones from pixel art fetched on demand. */
#include "SDL2/SDL.h"

typedef struct {
    int id;
    int walkable;
    int slow;              /* slowness 0-9: stepping off takes 1+slow steps' time */
    int dps;               /* damage per second while standing on it */
    int swim;              /* water: uses up Cardio */
    int custom;
    char name[24];
    char creator[13];      /* "-" for built-ins */
    SDL_Texture* tex;
    Uint32 avg;            /* average colour, for the world map */
    char* art;             /* custom tiles, once fetched */
    int requested;
    int loadTried;
    int order;             /* position in the server's catalog */
} LibTile;

typedef struct {
    int id;
    int level;
    int hp;
    int options[2];        /* talk, attack */
    int hasArt;
    int wander;            /* walks around within this many tiles (0 = stays put) */
    int cross;             /* can walk on tiles up to this slowness */
    int maxHit, def;       /* combat */
    int respawn;           /* seconds to come back after being killed */
    char name[25];
    char creator[13];
    SDL_Texture* tex;
    char* art;
    int requested;
    int loadTried;
} LibNpc;

void lib_init(SDL_Renderer* r);
int lib_version(void);             /* changes whenever new art arrives */

int tiles_count(void);
LibTile* tiles_at(int index);
LibTile* tiles_get(int id);
int tiles_indexOf(int id);
SDL_Texture* tiles_texture(int id);   /* never NULL (placeholder while loading) */
Uint32 tiles_avg(int id);
int tiles_walkable(int id);
int tiles_stepMs(int id);              /* how long a step off this tile takes */
const char* tiles_art(int id);        /* custom tiles only; NULL until fetched */

int npcTypes_count(void);
LibNpc* npcTypes_at(int index);
LibNpc* npcTypes_get(int id);
int npcTypes_indexOf(int id);
SDL_Texture* npcTypes_texture(int id);
const char* npcTypes_art(int id);
SDL_Texture* lib_placeholder(void);
void lib_resetRequests(void);        /* after logging out: fetch missing art again */

/* network input */
void lib_onTileCatalog(char* payload);
void lib_onTileArt(int id, const char* art);
void lib_onNpcCatalog(char* payload);
void lib_onNpcArt(int id, const char* art);
#endif
