#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Avatar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Everyone you can see: other players in your chunk (533/534 from the
 * server) and you. Also the yellow chat text over heads and the white
 * name shown when you hover over another player. */

#define MAX_OTHERS 32
#define CHAT_MS 5000

typedef struct {
    int used, id, x, y;
    char name[13];
    char look[LOOK_LEN + 1];
    char chat[204];
    Uint32 chatAt;
} Shown;

static Shown others[MAX_OTHERS];
static char myLook[LOOK_LEN + 1] = DEFAULT_LOOK;
static char myChat[204];
static Uint32 myChatAt;

void players_clear(void) {
    memset(others, 0, sizeof(others));
}

static Shown* byId(int id) {
    for (int i = 0; i < MAX_OTHERS; i++) {
        if (others[i].used && others[i].id == id)
            return &others[i];
    }
    return NULL;
}

void players_onHere(char** w, int n) {
    if (n < 6)
        return;
    int id = atoi(w[1]);
    if (id == *(yourPlayer->playerId))
        return;
    Shown* s = byId(id);
    for (int i = 0; s == NULL && i < MAX_OTHERS; i++) {
        if (!others[i].used) {
            s = &others[i];
            memset(s, 0, sizeof(*s));
        }
    }
    if (s == NULL)
        return;
    if (strcmp(s->name, w[4]) != 0)
        s->chat[0] = '\0';                 /* the slot went to someone else */
    s->used = 1;
    s->id = id;
    s->x = atoi(w[2]);
    s->y = atoi(w[3]);
    snprintf(s->name, sizeof(s->name), "%s", w[4]);
    snprintf(s->look, sizeof(s->look), "%s", w[5]);
}

void players_onGone(int id) {
    Shown* s = byId(id);
    if (s)
        s->used = 0;
}

void players_onChat(const char* name, const char* text) {
    if (strcmp(name, yourPlayer->playerName) == 0) {
        snprintf(myChat, sizeof(myChat), "%s", text);
        myChatAt = SDL_GetTicks();
        return;
    }
    for (int i = 0; i < MAX_OTHERS; i++) {
        if (others[i].used && strcmp(others[i].name, name) == 0) {
            snprintf(others[i].chat, sizeof(others[i].chat), "%s", text);
            others[i].chatAt = SDL_GetTicks();
        }
    }
}

void players_setMyLook(const char* look) {
    snprintf(myLook, sizeof(myLook), "%s", look);
}

const char* players_myLook(void) { return myLook; }

int players_count(void) { return MAX_OTHERS; }

static int sameChunk(int x, int y) {
    int px = *(yourPlayer->absX), py = *(yourPlayer->absY);
    return x >= 0 && y >= 0 && x / MAP_WIDTH == px / MAP_WIDTH && y / MAP_HEIGHT == py / MAP_HEIGHT;
}

int players_at(int i, int* x, int* y) {
    if (i < 0 || i >= MAX_OTHERS || !others[i].used || !sameChunk(others[i].x, others[i].y))
        return 0;
    *x = others[i].x;
    *y = others[i].y;
    return 1;
}

static SDL_Rect tileRect(int x, int y) {
    SDL_Rect r = {TILE_SIZE * (x % MAP_WIDTH), TILE_SIZE * (y % MAP_HEIGHT), TILE_SIZE, TILE_SIZE};
    return r;
}

void players_render(void) {
    /* new chunk: forget everyone from the old one (the server only tells us
     * about players in the chunk we're in) */
    static int lastSec = -1;
    int sec = computeMapDataSection(*(yourPlayer->absX), *(yourPlayer->absY));
    if (sec != lastSec) {
        lastSec = sec;
        for (int i = 0; i < MAX_OTHERS; i++) {
            if (others[i].used && !sameChunk(others[i].x, others[i].y))
                others[i].used = 0;
        }
    }
    for (int i = 0; i < MAX_OTHERS; i++) {
        if (!others[i].used || !sameChunk(others[i].x, others[i].y))
            continue;
        SDL_Rect r = tileRect(others[i].x, others[i].y);
        SDL_RenderCopy(uiRenderer, avatar_texture(others[i].look), NULL, &r);
    }
    if (*(yourPlayer->absX) >= 0) {
        SDL_Rect r = tileRect(*(yourPlayer->absX), *(yourPlayer->absY));
        SDL_RenderCopy(uiRenderer, avatar_texture(myLook), NULL, &r);
    }
}

/* text with a black outline, centred over a tile, kept inside the map */
static int label(SDL_Rect tile, const char* text, Uint32 color, int lift) {
    char lines[4][128];
    int n = 0, maxW = 0;
    /* wrap to ~170px */
    const char* p = text;
    while (*p && n < 4) {
        int len = 0, lastSpace = -1;
        char buf[128];
        while (p[len] && len < 127) {
            buf[len] = p[len];
            buf[len + 1] = '\0';
            if (ui_textWidth(UI_FONT_NORMAL, buf) > 170 && len > 0) break;
            if (p[len] == ' ') lastSpace = len;
            len++;
        }
        int take = len;
        if (p[len] && lastSpace > 0) take = lastSpace + 1;
        memcpy(lines[n], p, take);
        lines[n][take] = '\0';
        int w = ui_textWidth(UI_FONT_NORMAL, lines[n]);
        if (w > maxW) maxW = w;
        n++;
        p += take;
        if (take == 0) break;
    }
    int lh = ui_fontHeight(UI_FONT_NORMAL);
    int y = tile.y - 2 - lift - n * lh;
    if (y < 1) y = 1;
    for (int i = 0; i < n; i++) {
        int w = ui_textWidth(UI_FONT_NORMAL, lines[i]);
        int x = tile.x + TILE_SIZE / 2 - w / 2;
        if (x < 1) x = 1;
        if (x + w > VIEW_W - 1) x = VIEW_W - 1 - w;
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++)
                if (dx || dy) ui_text(UI_FONT_NORMAL, x + dx, y + dy, 0x000000ff, lines[i]);
        ui_text(UI_FONT_NORMAL, x, y, color, lines[i]);
        y += lh;
    }
    return n * lh;
}

static int chatVisible(const char* chat, Uint32 at) {
    return chat[0] && SDL_GetTicks() - at < CHAT_MS + 60 * (Uint32)strlen(chat);
}

void players_renderLabels(void) {
    SDL_Rect view = {0, 0, VIEW_W, VIEW_H};
    int hoverX = -1, hoverY = -1;
    if (ui_hover(view) && !builder_modalOpen()) {
        hoverX = ui.mx / TILE_SIZE;
        hoverY = ui.my / TILE_SIZE;
    }
    for (int i = 0; i < MAX_OTHERS; i++) {
        Shown* s = &others[i];
        if (!s->used || !sameChunk(s->x, s->y))
            continue;
        SDL_Rect r = tileRect(s->x, s->y);
        int used = chatVisible(s->chat, s->chatAt) ? label(r, s->chat, UI_YELLOW, 0) : 0;
        if (s->x % MAP_WIDTH == hoverX && s->y % MAP_HEIGHT == hoverY)
            label(r, s->name, UI_TEXT, used);
    }
    if (chatVisible(myChat, myChatAt) && *(yourPlayer->absX) >= 0)
        label(tileRect(*(yourPlayer->absX), *(yourPlayer->absY)), myChat, UI_YELLOW, 0);
}
