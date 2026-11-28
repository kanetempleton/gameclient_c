#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The minimap (bottom right): your chunk and the eight around it, one
 * pixel block per tile. You are the white dot. */

#define CT (MAP_WIDTH * MAP_HEIGHT)
#define PX 4                             /* screen pixels per tile */

typedef struct {
    int section;
    int has;                             /* built (0 = blank) */
    unsigned short tiles[CT];
    SDL_Texture* tex;
    int texVersion;
    char texKey[CT * 3 + 1];             /* map data the texture was built from */
} MiniChunk;

static MiniChunk grid[9];                /* row-major, centre = 4 */
static int centerSection = 0;
static int requestedFor = 0;

static int sectionAt(int cx, int cy) { return 100000000 + (cx + 714) * 10000 + (cy + 833); }

void minimap_reset(void) {
    requestedFor = 0;
    centerSection = 0;
}

void minimap_request(void) {
    static Uint32 askedAt;
    int sec = computeMapDataSection(*(yourPlayer->absX), *(yourPlayer->absY));
    if (sec == requestedFor && (sec == centerSection || SDL_GetTicks() - askedAt < 3000))
        return;                            /* asked already (ask again if no answer in 3s) */
    requestedFor = sec;
    askedAt = SDL_GetTicks();
    net_requestMinimap();
}

/* 567 center ; sec,data|sec,data... (chunks not listed are blank) */
void minimap_onData(char** w, int n) {
    if (n < 3)
        return;
    centerSection = atoi(w[1]);
    int rest = centerSection - 100000000;
    int cx = rest / 10000 - 714, cy = rest % 10000 - 833;
    for (int i = 0; i < 9; i++) {
        grid[i].section = sectionAt(cx + i % 3 - 1, cy + i / 3 - 1);
        grid[i].has = 0;
        memset(grid[i].tiles, 0, sizeof(grid[i].tiles));
        grid[i].texKey[0] = '\0';
    }
    if (strcmp(w[2], "-") == 0)
        return;
    char* save = NULL;
    for (char* e = strtok_r(w[2], "|", &save); e; e = strtok_r(NULL, "|", &save)) {
        char* comma = strchr(e, ',');
        if (comma == NULL || strlen(comma + 1) < CT * 3)
            continue;
        int sec = atoi(e);
        for (int i = 0; i < 9; i++) {
            if (grid[i].section != sec)
                continue;
            grid[i].has = 1;
            for (int t = 0; t < CT; t++) {
                char code[4] = {comma[1 + 3 * t], comma[2 + 3 * t], comma[3 + 3 * t], '\0'};
                grid[i].tiles[t] = (unsigned short)strtol(code, NULL, 36);
            }
        }
    }
}

static void buildTexture(MiniChunk* c, const char* key) {
    if (c->tex && c->texVersion == lib_version() && strcmp(c->texKey, key) == 0)
        return;
    if (c->tex)
        SDL_DestroyTexture(c->tex);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, MAP_WIDTH, MAP_HEIGHT, 32, SDL_PIXELFORMAT_RGBA8888);
    Uint32* px = (Uint32*)s->pixels;
    for (int t = 0; t < CT; t++) {
        Uint32 col = c->has ? tiles_avg(c->tiles[t]) : 0x0d1a2aff;   /* blank: dark blue */
        px[(t / MAP_WIDTH) * (s->pitch / 4) + t % MAP_WIDTH] = col | 0xff;
    }
    c->tex = SDL_CreateTextureFromSurface(uiRenderer, s);
    SDL_FreeSurface(s);
    c->texVersion = lib_version();
    snprintf(c->texKey, sizeof(c->texKey), "%s", key);
}

/* is the tile at world (x, y) walkable? -1 if we don't know (yet) */
int minimap_walkable(int x, int y) {
    int sec = computeMapDataSection(x, y);
    for (int i = 0; i < 9; i++) {
        if (grid[i].section == sec && centerSection == computeMapDataSection(*(yourPlayer->absX), *(yourPlayer->absY))) {
            if (!grid[i].has)
                return 1;                  /* blank chunk: empty ground */
            return tiles_walkable(grid[i].tiles[(y % MAP_HEIGHT) * MAP_WIDTH + x % MAP_WIDTH]);
        }
    }
    return -1;
}

void minimap_render(SDL_Rect area) {
    ui_claim(area);
    ui_panel(area);
    minimap_request();
    int px = *(yourPlayer->absX), py = *(yourPlayer->absY);
    int mySec = computeMapDataSection(px, py);
    ui_text(UI_FONT_SMALL, area.x + 8, area.y + 5, UI_YELLOW, "Minimap");
    char where[32];
    snprintf(where, sizeof(where), "%d, %d", px, py);
    ui_text(UI_FONT_SMALL, area.x + area.w - 8 - ui_textWidth(UI_FONT_SMALL, where), area.y + 5, UI_DIM, where);

    int cw = MAP_WIDTH * PX, ch = MAP_HEIGHT * PX;
    int ox = area.x + (area.w - 3 * cw) / 2, oy = area.y + 22;
    SDL_Rect mapArea = {ox, oy, 3 * cw, 3 * ch};
    ui_fill(mapArea, 0x05070bff);
    /* your chunk is drawn from the map you're standing on, so it shows at
     * once; the eight around it fill in when the server's answer arrives */
    int haveNeighbours = centerSection == mySec;
    char* live = mainGUI->gameState->gameMap->mapstring;
    for (int i = 0; i < 9; i++) {
        MiniChunk* c = &grid[i];
        SDL_Rect r = {ox + (i % 3) * cw, oy + (i / 3) * ch, cw, ch};
        if (i == 4) {
            if (live == NULL || strlen(live) < CT * 3)
                continue;
            c->has = 1;
            for (int t = 0; t < CT; t++) {
                char code[4] = {live[3 * t], live[3 * t + 1], live[3 * t + 2], '\0'};
                c->tiles[t] = (unsigned short)strtol(code, NULL, 36);
            }
            buildTexture(c, live);
        } else if (haveNeighbours) {
            buildTexture(c, c->has ? "built" : "blank");
        } else {
            continue;                      /* not here yet: leave it dark */
        }
        SDL_RenderCopy(uiRenderer, c->tex, NULL, &r);
    }
    /* chunk borders */
    for (int k = 1; k < 3; k++) {
        ui_line(ox + k * cw, oy, ox + k * cw, oy + 3 * ch - 1, 0x00000080);
        ui_line(ox, oy + k * ch, ox + 3 * cw - 1, oy + k * ch, 0x00000080);
    }
    ui_outline((SDL_Rect){ox + cw - 1, oy + ch - 1, cw + 2, ch + 2}, 0xffffff60);
    /* NPCs (cyan) and other players (yellow) in your chunk */
    for (int i = 0; i < npcs_count(); i++) {
        ScreenNpc* n = npcs_slot(i);
        if (n && computeMapDataSection(n->x, n->y) == mySec)
            ui_fill((SDL_Rect){ox + cw + (n->x % MAP_WIDTH) * PX + 1, oy + ch + (n->y % MAP_HEIGHT) * PX + 1, 2, 2}, UI_CYAN);
    }
    for (int i = 0; i < players_count(); i++) {
        int x, y;
        if (players_at(i, &x, &y))
            ui_fill((SDL_Rect){ox + cw + (x % MAP_WIDTH) * PX, oy + ch + (y % MAP_HEIGHT) * PX, PX, PX}, 0xffe000ff);
    }
    /* you */
    if (px >= 0 && py >= 0) {
        SDL_Rect dot = {ox + cw + (px % MAP_WIDTH) * PX - 1, oy + ch + (py % MAP_HEIGHT) * PX - 1, PX + 2, PX + 2};
        ui_fill(dot, 0x000000ff);
        ui_fill((SDL_Rect){dot.x + 1, dot.y + 1, PX, PX}, 0xffffffff);
    }
    ui_outline(mapArea, 0x777777ff);
    ui_text(UI_FONT_SMALL, area.x + 8, area.y + area.h - 16, 0x777777ff, "Click for the world map");
    if (ui_clicked(area))
        worldMap_open();
}
