#include "Library.h"
#include "Art.h"
#include "UI.h"
#include "../../net/communication/BuilderNet.h"
#include "SDL2/SDL_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LIB_TILES 4096
#define MAX_LIB_NPCS 2048

static LibTile tiles[MAX_LIB_TILES];
static int numTiles = 0;
static LibNpc npcs[MAX_LIB_NPCS];
static int numNpcs = 0;
static SDL_Renderer* rend;
static SDL_Texture* placeholder;
static SDL_Texture* npcPlaceholder;
static int version = 1;

int lib_version(void) { return version; }

static SDL_Texture* makePlaceholder(void) {
    /* a dark tile with a faint "?" pattern while the real art loads */
    char art[ART_LEN + 1];
    for (int i = 0; i < ART_LEN; i++) {
        int x = i % ART_SIZE, y = i / ART_SIZE;
        art[i] = ((x / 4 + y / 4) % 2) ? art_char(3) : art_char(2);
    }
    art[ART_LEN] = '\0';
    return art_texture(rend, art);
}

void lib_init(SDL_Renderer* r) {
    rend = r;
    placeholder = makePlaceholder();
    npcPlaceholder = ui_loadTexture("data/assets/entity/npc/default.png");
}

SDL_Texture* lib_placeholder(void) { return placeholder; }

/* ---------------- tiles ---------------- */

/* Only tiles from the server's catalog are listed (pickers); tiles seen on
 * the map before the catalog arrived are kept at the end, unlisted. */
static int listedTiles(void) {
    int n = 0;
    while (n < numTiles && tiles[n].order != (1 << 30))
        n++;
    return n;
}

int tiles_count(void) { return listedTiles(); }
LibTile* tiles_at(int i) { return (i >= 0 && i < listedTiles()) ? &tiles[i] : NULL; }

void lib_resetRequests(void) {
    for (int i = 0; i < numTiles; i++)
        if (tiles[i].art == NULL) tiles[i].requested = 0;
    for (int i = 0; i < numNpcs; i++)
        if (npcs[i].art == NULL) npcs[i].requested = 0;
}

int tiles_indexOf(int id) {
    for (int i = 0; i < listedTiles(); i++) {
        if (tiles[i].id == id)
            return i;
    }
    return -1;
}

LibTile* tiles_get(int id) {
    for (int i = 0; i < numTiles; i++) {
        if (tiles[i].id == id)
            return &tiles[i];
    }
    return NULL;
}

static void loadTile(LibTile* t) {
    if (t->tex != NULL)
        return;
    if (t->custom) {
        if (t->art) {
            t->tex = art_texture(rend, t->art);
            t->avg = art_averageColor(t->art);
        } else if (!t->requested) {
            t->requested = 1;
            net_requestTileArt(t->id);
        }
        return;
    }
    if (t->loadTried)
        return;
    t->loadTried = 1;
    char path[64];
    snprintf(path, sizeof(path), "data/assets/map/%d.png", t->id);
    SDL_Surface* s = IMG_Load(path);
    if (s) {
        t->avg = surface_averageColor(s);
        t->tex = SDL_CreateTextureFromSurface(rend, s);
        SDL_FreeSurface(s);
    }
}

SDL_Texture* tiles_texture(int id) {
    LibTile* t = tiles_get(id);
    if (t == NULL) {
        /* not in the catalog (yet): the built-in PNG may still exist */
        if (numTiles < MAX_LIB_TILES && id >= 0 && id < 1000) {
            LibTile* n = &tiles[numTiles++];
            memset(n, 0, sizeof(*n));
            n->id = id;
            n->walkable = 1;
            n->order = 1 << 30;        /* sorted after catalog entries */
            snprintf(n->name, sizeof(n->name), "Tile %d", id);
            t = n;
        } else {
            return placeholder;
        }
    }
    loadTile(t);
    return t->tex ? t->tex : placeholder;
}

Uint32 tiles_avg(int id) {
    LibTile* t = tiles_get(id);
    if (t == NULL)
        return 0x202020ff;
    loadTile(t);
    return t->avg ? t->avg : 0x303030ff;
}

int tiles_walkable(int id) {
    LibTile* t = tiles_get(id);
    return t == NULL ? 1 : t->walkable;
}

#define STEP_MS 145                      /* a little over the server's limit (140 ms) */
int tiles_stepMs(int id) {
    LibTile* t = tiles_get(id);
    int slow = t ? t->slow : 0;
    return STEP_MS * (1 + slow);          /* slowness N: N+1 times as long */
}

const char* tiles_art(int id) {
    LibTile* t = tiles_get(id);
    if (t == NULL || !t->custom)
        return NULL;
    loadTile(t);
    return t->art;
}

static int byOrder(const void* a, const void* b) {
    const LibTile* x = a;
    const LibTile* y = b;
    return x->order < y->order ? -1 : x->order > y->order;
}

/* "id,walk,custom,name|id,walk,custom,name|..." */
void lib_onTileCatalog(char* payload) {
    static int nextOrder = 0;
    char* save = NULL;
    for (char* e = strtok_r(payload, "|", &save); e; e = strtok_r(NULL, "|", &save)) {
        int id, walk, custom, slow = 0, dps = 0, swim = 0, off = 0;
        char creator[16] = "-";
        /* id,walk,custom,slow,dps,swim,creator,name (older servers: id,walk,custom,name) */
        if (sscanf(e, "%d,%d,%d,%d,%d,%d,%15[^,],%n", &id, &walk, &custom, &slow, &dps, &swim, creator, &off) < 7 || off == 0) {
            off = 0;
            strcpy(creator, "-");
            slow = dps = swim = 0;
            if (sscanf(e, "%d,%d,%d,%n", &id, &walk, &custom, &off) < 3 || off == 0)
                continue;
        }
        LibTile* t = tiles_get(id);
        if (t == NULL) {
            if (numTiles >= MAX_LIB_TILES)
                continue;
            t = &tiles[numTiles++];
            memset(t, 0, sizeof(*t));
            t->id = id;
        }
        if (t->order == 0 || t->order == (1 << 30))
            t->order = ++nextOrder;
        t->walkable = walk;
        t->slow = slow;
        t->dps = dps;
        t->swim = swim;
        snprintf(t->creator, sizeof(t->creator), "%s", creator);
        if (custom && !t->custom) {        /* an admin repainted a built-in: fetch its art */
            if (t->tex)
                SDL_DestroyTexture(t->tex);
            t->tex = NULL;
            t->requested = 0;
            t->loadTried = 0;
        }
        t->custom = custom;
        snprintf(t->name, sizeof(t->name), "%s", e + off);
    }
    qsort(tiles, numTiles, sizeof(LibTile), byOrder);   /* keep the server's order */
    version++;
}

void lib_onTileArt(int id, const char* art) {
    LibTile* t = tiles_get(id);
    if (t == NULL || !art_valid(art))
        return;
    free(t->art);
    t->art = strdup(art);
    if (t->tex)
        SDL_DestroyTexture(t->tex);
    t->tex = NULL;
    t->custom = 1;
    loadTile(t);
    version++;
}

/* ---------------- NPC types ---------------- */

int npcTypes_count(void) { return numNpcs; }
LibNpc* npcTypes_at(int i) { return (i >= 0 && i < numNpcs) ? &npcs[i] : NULL; }

int npcTypes_indexOf(int id) {
    for (int i = 0; i < numNpcs; i++) {
        if (npcs[i].id == id)
            return i;
    }
    return -1;
}

LibNpc* npcTypes_get(int id) {
    int i = npcTypes_indexOf(id);
    return i >= 0 ? &npcs[i] : NULL;
}

static void loadNpc(LibNpc* n) {
    if (n->tex != NULL)
        return;
    if (n->hasArt) {
        if (n->art)
            n->tex = art_texture(rend, n->art);
        else if (!n->requested) {
            n->requested = 1;
            net_requestNpcArt(n->id);
        }
        return;
    }
    if (n->loadTried)
        return;
    n->loadTried = 1;
    char path[64];
    snprintf(path, sizeof(path), "data/assets/entity/npc/%d.png", n->id);
    n->tex = ui_loadTexture(path);
}

SDL_Texture* npcTypes_texture(int id) {
    LibNpc* n = npcTypes_get(id);
    if (n == NULL)
        return npcPlaceholder;
    loadNpc(n);
    return n->tex ? n->tex : npcPlaceholder;
}

const char* npcTypes_art(int id) {
    LibNpc* n = npcTypes_get(id);
    if (n == NULL || !n->hasArt)
        return NULL;
    loadNpc(n);
    return n->art;
}

/* "id,lvl,hp,ops,hasArt,creator,name|..." */
void lib_onNpcCatalog(char* payload) {
    char* save = NULL;
    for (char* e = strtok_r(payload, "|", &save); e; e = strtok_r(NULL, "|", &save)) {
        int id, lvl, hp, hasArt, wander = 0, cross = 0, maxHit = 0, def = 0, respawn = 60, off = 0;
        char ops[3] = "00", creator[16] = "-";
        /* id,lvl,hp,ops,hasArt,wander,cross,maxhit,def,respawn,creator,name (older servers have fewer) */
        if (sscanf(e, "%d,%d,%d,%2[01],%d,%d,%d,%d,%d,%d,%15[^,],%n", &id, &lvl, &hp, ops, &hasArt, &wander, &cross,
                   &maxHit, &def, &respawn, creator, &off) < 11 || off == 0) {
            off = 0;
            maxHit = def = 0;
            respawn = 60;
        }
        if (off == 0 && (sscanf(e, "%d,%d,%d,%2[01],%d,%d,%d,%15[^,],%n", &id, &lvl, &hp, ops, &hasArt, &wander, &cross, creator, &off) < 8 || off == 0)) {
            off = 0;
            wander = cross = 0;
            if (sscanf(e, "%d,%d,%d,%2[01],%d,%15[^,],%n", &id, &lvl, &hp, ops, &hasArt, creator, &off) < 6 || off == 0)
                continue;
        }
        LibNpc* n = npcTypes_get(id);
        if (n == NULL) {
            if (numNpcs >= MAX_LIB_NPCS)
                continue;
            n = &npcs[numNpcs++];
            memset(n, 0, sizeof(*n));
            n->id = id;
        }
        n->level = lvl;
        n->hp = hp;
        n->options[0] = ops[0] == '1';
        n->options[1] = ops[1] == '1';
        n->hasArt = hasArt;
        n->wander = wander;
        n->cross = cross;
        n->maxHit = maxHit;
        n->def = def;
        n->respawn = respawn;
        snprintf(n->creator, sizeof(n->creator), "%s", creator);
        snprintf(n->name, sizeof(n->name), "%s", e + off);
    }
    version++;
}

void lib_onNpcArt(int id, const char* art) {
    LibNpc* n = npcTypes_get(id);
    if (n == NULL || !art_valid(art))
        return;
    free(n->art);
    n->art = strdup(art);
    if (n->tex)
        SDL_DestroyTexture(n->tex);
    n->tex = NULL;
    n->hasArt = 1;
    loadNpc(n);
    version++;
}
