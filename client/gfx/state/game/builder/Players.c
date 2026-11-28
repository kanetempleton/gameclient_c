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
    int hp, maxHp;
    char name[13];
    char look[LOOK_LEN + 1];
    char chat[204];
    Uint32 chatAt;
} Shown;

static Shown others[MAX_OTHERS];
static char myLook[LOOK_LEN + 1] = DEFAULT_LOOK;
static char myChat[204];
static Uint32 myChatAt;
static int myHp = 10, myMaxHp = 10;
static Uint32 diedAt;

#define SPLAT_MS 1100
#define MAX_SPLATS 16
static struct {
    int id;                              /* player id (yours included) */
    int amount;
    Uint32 at;
} splats[MAX_SPLATS];

void players_clear(void) {
    memset(others, 0, sizeof(others));
    memset(splats, 0, sizeof(splats));
    diedAt = 0;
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
    s->hp = n > 7 ? atoi(w[6]) : 10;
    s->maxHp = n > 7 ? atoi(w[7]) : 10;
}

void players_setMyHealth(int hp, int maxHp) {
    myHp = hp;
    myMaxHp = maxHp;
}

/* 575 id ; damage ; hp ; maxhp  (damage 0 = just healed) */
void players_onHit(char** w, int n) {
    if (n < 5)
        return;
    int id = atoi(w[1]), dmg = atoi(w[2]), hp = atoi(w[3]), max = atoi(w[4]);
    if (id == *(yourPlayer->playerId)) {
        myHp = hp;
        myMaxHp = max;
    } else {
        Shown* s = byId(id);
        if (s) {
            s->hp = hp;
            s->maxHp = max;
        }
    }
    if (dmg <= 0)
        return;
    int slot = 0;                        /* reuse the oldest */
    for (int i = 1; i < MAX_SPLATS; i++) {
        if (splats[i].at < splats[slot].at)
            slot = i;
    }
    splats[slot].id = id;
    splats[slot].amount = dmg;
    splats[slot].at = SDL_GetTicks() | 1;
}

void players_onDied(void) {
    diedAt = SDL_GetTicks() | 1;
    walk_stop();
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

/* RuneScape-style: green for health left, red for health lost */
static void healthBar(SDL_Rect tile, int hp, int maxHp) {
    if (maxHp <= 0)
        return;
    SDL_Rect bar = {tile.x + 3, tile.y - 6, TILE_SIZE - 6, 4};
    if (bar.y < 0)
        bar.y = 0;
    int green = hp <= 0 ? 0 : hp >= maxHp ? bar.w : bar.w * hp / maxHp;
    if (hp > 0 && green == 0)
        green = 1;
    ui_fill(bar, 0xd01010ff);
    ui_fill((SDL_Rect){bar.x, bar.y, green, bar.h}, 0x10c010ff);
    ui_outline((SDL_Rect){bar.x - 1, bar.y - 1, bar.w + 2, bar.h + 2}, 0x000000a0);
}

static void splat(SDL_Rect tile, int amount, int nth) {
    char num[8];
    snprintf(num, sizeof(num), "%d", amount);
    int cx = tile.x + TILE_SIZE / 2 + (nth % 2 ? 9 : 0), cy = tile.y + 13 + (nth / 2) * 6;
    /* a red blob with a dark rim */
    static const int rows[16] = {5, 8, 9, 10, 11, 11, 11, 11, 11, 11, 11, 11, 10, 9, 8, 5};
    for (int r = 0; r < 16; r++) {
        int half = rows[r];
        ui_fill((SDL_Rect){cx - half - 1, cy - 8 + r, 2 * half + 2, 1}, 0x3a0000ff);
    }
    for (int r = 1; r < 15; r++) {
        int half = rows[r] - 1;
        ui_fill((SDL_Rect){cx - half - 1, cy - 8 + r, 2 * half + 2, 1}, 0xc8101aff);
    }
    int w = ui_textWidth(UI_FONT_NORMAL, num), h = ui_fontHeight(UI_FONT_NORMAL);
    ui_text(UI_FONT_NORMAL, cx - w / 2 + 1, cy - h / 2 + 1, 0x000000ff, num);
    ui_text(UI_FONT_NORMAL, cx - w / 2, cy - h / 2, 0xffffffff, num);
}

static void splatsFor(int id, SDL_Rect tile) {
    Uint32 now = SDL_GetTicks();
    int nth = 0;
    for (int i = 0; i < MAX_SPLATS; i++) {
        if (splats[i].at && splats[i].id == id && now - splats[i].at < SPLAT_MS)
            splat(tile, splats[i].amount, nth++);
    }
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
        healthBar(r, s->hp, s->maxHp);
        splatsFor(s->id, r);
        int used = chatVisible(s->chat, s->chatAt) ? label(r, s->chat, UI_YELLOW, 6) : 0;
        if (s->x % MAP_WIDTH == hoverX && s->y % MAP_HEIGHT == hoverY)
            label(r, s->name, UI_TEXT, 6 + used);
    }
    if (*(yourPlayer->absX) >= 0) {
        SDL_Rect me = tileRect(*(yourPlayer->absX), *(yourPlayer->absY));
        healthBar(me, myHp, myMaxHp);
        splatsFor(*(yourPlayer->playerId), me);
        if (chatVisible(myChat, myChatAt))
            label(me, myChat, UI_YELLOW, 6);
    }
    if (diedAt && SDL_GetTicks() - diedAt < 3000) {
        SDL_Rect view = {0, VIEW_H / 2 - 30, VIEW_W, 60};
        ui_fill(view, 0x000000a0);
        int w = ui_textWidth(UI_FONT_BIG, "You died.");
        ui_text(UI_FONT_BIG, VIEW_W / 2 - w / 2 + 2, VIEW_H / 2 - 10 + 2, 0x000000ff, "You died.");
        ui_text(UI_FONT_BIG, VIEW_W / 2 - w / 2, VIEW_H / 2 - 10, 0xff3030ff, "You died.");
    }
}
