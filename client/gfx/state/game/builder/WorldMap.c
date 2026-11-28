#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The world map: every chunk that has been built, drawn from the real map
 * data. Drag to pan, scroll to zoom, click a chunk and travel there. */

#define MAX_CHUNKS 8000
#define CHUNK_TILES (MAP_WIDTH * MAP_HEIGHT)

typedef struct {
    int section, cx, cy;
    char builtBy[13];
    unsigned short tiles[CHUNK_TILES];
    SDL_Texture* small;        /* one pixel per tile (average colours) */
    int smallVersion;
} WChunk;

static WChunk* chunks = NULL;
static int numChunks = 0;
static int receiving = 0;

static const int zooms[] = {2, 4, 8, 16, 32};
#define NUM_ZOOMS 5

static struct {
    int open, loading, everLoaded;
    int zoom;                  /* index into zooms */
    double camX, camY;         /* world tile at the centre of the view */
    int dragging, dragMoved, dragX, dragY;
    double dragCamX, dragCamY;
    int selected;              /* index into chunks, -1 = none */
    int myX, myY;
} W;

static const SDL_Rect VIEW = {12, 40, 616, 470};

int worldMap_isOpen(void) { return W.open; }

void worldMap_open(void) {
    if (chunks == NULL)
        chunks = calloc(MAX_CHUNKS, sizeof(WChunk));
    W.open = 1;
    W.loading = 1;
    W.selected = -1;
    W.dragging = 0;
    if (!W.everLoaded)
        W.zoom = 1;
    net_requestWorldMap();
}

static void chunkCoords(int section, int* cx, int* cy) {
    int rest = section - 100000000;
    *cx = rest / 10000 - 714;
    *cy = rest % 10000 - 833;
}

/* 566 B count | 566 C entries | 566 E myX myY */
void worldMap_onMessage(char** w, int n) {
    if (n < 2 || chunks == NULL)
        return;
    if (strcmp(w[1], "B") == 0) {
        for (int i = 0; i < numChunks; i++) {
            if (chunks[i].small)
                SDL_DestroyTexture(chunks[i].small);
        }
        numChunks = 0;
        receiving = 1;
    } else if (strcmp(w[1], "C") == 0 && n > 2 && receiving) {
        char* save = NULL;
        for (char* e = strtok_r(w[2], "|", &save); e && numChunks < MAX_CHUNKS; e = strtok_r(NULL, "|", &save)) {
            char* parts[3];
            if (splitExact(e, ",", parts, 3) < 3 || strlen(parts[2]) < CHUNK_TILES * 3)
                continue;
            WChunk* c = &chunks[numChunks++];
            memset(c, 0, sizeof(*c));
            c->section = atoi(parts[0]);
            chunkCoords(c->section, &c->cx, &c->cy);
            snprintf(c->builtBy, sizeof(c->builtBy), "%s", parts[1]);
            for (int t = 0; t < CHUNK_TILES; t++) {
                char code[4] = {parts[2][3 * t], parts[2][3 * t + 1], parts[2][3 * t + 2], '\0'};
                c->tiles[t] = (unsigned short)strtol(code, NULL, 36);
            }
        }
    } else if (strcmp(w[1], "E") == 0 && n > 3) {
        receiving = 0;
        W.loading = 0;
        W.myX = atoi(w[2]);
        W.myY = atoi(w[3]);
        if (W.open) {                  /* start centred on the player */
            W.camX = W.myX + 0.5;
            W.camY = W.myY + 0.5;
        }
        W.everLoaded = 1;
    }
}

static void buildSmall(WChunk* c) {
    if (c->small && c->smallVersion == lib_version())
        return;
    if (c->small)
        SDL_DestroyTexture(c->small);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, MAP_WIDTH, MAP_HEIGHT, 32, SDL_PIXELFORMAT_RGBA8888);
    Uint32* px = (Uint32*)s->pixels;
    for (int t = 0; t < CHUNK_TILES; t++)
        px[(t / MAP_WIDTH) * (s->pitch / 4) + t % MAP_WIDTH] = tiles_avg(c->tiles[t]) | 0xff;
    c->small = SDL_CreateTextureFromSurface(uiRenderer, s);
    SDL_FreeSurface(s);
    c->smallVersion = lib_version();
}

static int wmX(double wx) { return VIEW.x + VIEW.w / 2 + (int)((wx - W.camX) * zooms[W.zoom]); }
static int wmY(double wy) { return VIEW.y + VIEW.h / 2 + (int)((wy - W.camY) * zooms[W.zoom]); }
static double worldXAt(int sx) { return W.camX + (double)(sx - VIEW.x - VIEW.w / 2) / zooms[W.zoom]; }
static double worldYAt(int sy) { return W.camY + (double)(sy - VIEW.y - VIEW.h / 2) / zooms[W.zoom]; }

static int chunkAt(int sx, int sy) {
    double wx = worldXAt(sx), wy = worldYAt(sy);
    if (wx < 0 || wy < 0)
        return -1;
    int cx = (int)wx / MAP_WIDTH, cy = (int)wy / MAP_HEIGHT;
    for (int i = 0; i < numChunks; i++) {
        if (chunks[i].cx == cx && chunks[i].cy == cy)
            return i;
    }
    return -1;
}

static void setZoom(int z, int aroundX, int aroundY) {
    if (z < 0) z = 0;
    if (z >= NUM_ZOOMS) z = NUM_ZOOMS - 1;
    double wx = worldXAt(aroundX), wy = worldYAt(aroundY);
    W.zoom = z;
    /* keep the point under the mouse in place */
    W.camX = wx - (double)(aroundX - VIEW.x - VIEW.w / 2) / zooms[W.zoom];
    W.camY = wy - (double)(aroundY - VIEW.y - VIEW.h / 2) / zooms[W.zoom];
}

void worldMap_render(void) {
    SDL_Rect win = {0, 0, 640, 576};
    ui_pushOverlay(win);
    ui_fill(win, 0x0b0f16f8);
    ui_outline(win, UI_BORDER);
    ui_text(UI_FONT_BIG, 16, 10, UI_YELLOW, "World Map");
    ui_textf(UI_FONT_SMALL, 130, 16, UI_DIM, "%d chunks built.  Drag to move, scroll to zoom, click a chunk to travel.", numChunks);

    int z = zooms[W.zoom];
    /* input: drag to pan, wheel to zoom */
    int inView = ui_inRect(VIEW, ui.mx, ui.my);
    if (inView && ui.pressed) {
        W.dragging = 1;
        W.dragMoved = 0;
        W.dragX = ui.mx;
        W.dragY = ui.my;
        W.dragCamX = W.camX;
        W.dragCamY = W.camY;
        ui_eatClick();
    }
    if (W.dragging) {
        if (abs(ui.mx - W.dragX) + abs(ui.my - W.dragY) > 4)
            W.dragMoved = 1;
        W.camX = W.dragCamX - (double)(ui.mx - W.dragX) / z;
        W.camY = W.dragCamY - (double)(ui.my - W.dragY) / z;
        if (!ui.down) {
            W.dragging = 0;
            if (!W.dragMoved)
                W.selected = chunkAt(ui.mx, ui.my);
        }
    }
    if (inView && ui.wheel) {
        setZoom(W.zoom + (ui.wheel > 0 ? 1 : -1), ui.mx, ui.my);
        ui.wheel = 0;
        z = zooms[W.zoom];
    }
    double pan = 60.0 / z;
    if (ui.keyLeft) W.camX -= pan;
    if (ui.keyRight) W.camX += pan;
    if (ui.keyUp) W.camY -= pan;
    if (ui.keyDown) W.camY += pan;

    /* the map */
    ui_fill(VIEW, 0x05070bff);
    SDL_RenderSetClipRect(uiRenderer, &VIEW);
    /* faint chunk grid */
    int gx0 = (int)(worldXAt(VIEW.x) / MAP_WIDTH) - 1, gx1 = (int)(worldXAt(VIEW.x + VIEW.w) / MAP_WIDTH) + 1;
    int gy0 = (int)(worldYAt(VIEW.y) / MAP_HEIGHT) - 1, gy1 = (int)(worldYAt(VIEW.y + VIEW.h) / MAP_HEIGHT) + 1;
    if (z >= 4 && gx1 - gx0 < 200 && gy1 - gy0 < 200) {
        for (int gx = gx0; gx <= gx1; gx++)
            ui_line(wmX(gx * MAP_WIDTH), VIEW.y, wmX(gx * MAP_WIDTH), VIEW.y + VIEW.h, 0x1a2230ff);
        for (int gy = gy0; gy <= gy1; gy++)
            ui_line(VIEW.x, wmY(gy * MAP_HEIGHT), VIEW.x + VIEW.w, wmY(gy * MAP_HEIGHT), 0x1a2230ff);
    }
    int hover = inView && !W.dragging ? chunkAt(ui.mx, ui.my) : -1;
    for (int i = 0; i < numChunks; i++) {
        WChunk* c = &chunks[i];
        SDL_Rect r = {wmX(c->cx * MAP_WIDTH), wmY(c->cy * MAP_HEIGHT), MAP_WIDTH * z, MAP_HEIGHT * z};
        if (r.x > VIEW.x + VIEW.w || r.y > VIEW.y + VIEW.h || r.x + r.w < VIEW.x || r.y + r.h < VIEW.y)
            continue;
        if (z >= 8) {
            for (int t = 0; t < CHUNK_TILES; t++) {
                SDL_Rect tr = {r.x + (t % MAP_WIDTH) * z, r.y + (t / MAP_WIDTH) * z, z, z};
                SDL_RenderCopy(uiRenderer, tiles_texture(c->tiles[t]), NULL, &tr);
            }
        } else {
            buildSmall(c);
            SDL_RenderCopy(uiRenderer, c->small, NULL, &r);
        }
        if (i == W.selected)
            ui_outline(r, UI_YELLOW);
        else if (i == hover)
            ui_outline(r, 0xffffffaa);
    }
    /* you are here */
    int px = wmX(W.myX + 0.5), py = wmY(W.myY + 0.5);
    int pulse = (SDL_GetTicks() / 300) % 2;
    int ps = z < 4 ? 4 : z / 2 + 2;
    ui_fill((SDL_Rect){px - ps / 2 - 1, py - ps / 2 - 1, ps + 2, ps + 2}, 0x000000ff);
    ui_fill((SDL_Rect){px - ps / 2, py - ps / 2, ps, ps}, pulse ? 0xff3030ff : 0xffe14aff);
    SDL_RenderSetClipRect(uiRenderer, NULL);
    ui_outline(VIEW, 0x556070ff);
    if (W.loading)
        ui_textCentered(UI_FONT_NORMAL, (SDL_Rect){VIEW.x, VIEW.y + 8, VIEW.w, 20}, UI_DIM, "Loading the map...");
    if (!W.loading && numChunks == 0)
        ui_textCentered(UI_FONT_NORMAL, VIEW, UI_DIM, "Nothing has been built yet.");

    /* footer */
    int fy = VIEW.y + VIEW.h + 10;
    if (ui_button((SDL_Rect){12, fy, 28, 26}, "-"))
        setZoom(W.zoom - 1, VIEW.x + VIEW.w / 2, VIEW.y + VIEW.h / 2);
    if (ui_button((SDL_Rect){44, fy, 28, 26}, "+"))
        setZoom(W.zoom + 1, VIEW.x + VIEW.w / 2, VIEW.y + VIEW.h / 2);
    if (ui_button((SDL_Rect){78, fy, 86, 26}, "Find me")) {
        W.camX = W.myX + 0.5;
        W.camY = W.myY + 0.5;
    }
    int info = W.selected >= 0 ? W.selected : hover;
    if (info >= 0) {
        WChunk* c = &chunks[info];
        char by[40];
        snprintf(by, sizeof(by), strcmp(c->builtBy, "-") ? "built by %s" : "original world", c->builtBy);
        ui_textf(UI_FONT_NORMAL, 176, fy + 6, info == W.selected ? UI_YELLOW : UI_TEXT, "Chunk %d, %d  -  %s", c->cx, c->cy, by);
    } else {
        ui_textf(UI_FONT_NORMAL, 176, fy + 6, UI_DIM, "You are at %d, %d (chunk %d, %d)", W.myX, W.myY, W.myX / MAP_WIDTH, W.myY / MAP_HEIGHT);
    }
    int mine = W.selected >= 0 && chunks[W.selected].cx == W.myX / MAP_WIDTH && chunks[W.selected].cy == W.myY / MAP_HEIGHT;
    if (ui_buttonEx((SDL_Rect){444, fy, 104, 26}, mine ? "You're here" : "Travel here", W.selected >= 0 && !mine, W.selected >= 0 && !mine)
        || (ui.keyEnter && W.selected >= 0 && !mine)) {
        net_travel(chunks[W.selected].section);
        W.open = 0;
    }
    if (ui_button((SDL_Rect){556, fy, 72, 26}, "Close") || ui.keyEscape)
        W.open = 0;
    ui_eatClick();
    ui_popOverlay();
}
