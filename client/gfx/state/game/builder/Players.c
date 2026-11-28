#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Avatar.h"
#include "../../../ui/Items.h"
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
    int weapon, head;                    /* worn items (drawn over them) */
    Uint32 combatAt;                     /* last hit/attack: shows the health bar */
    Uint32 swingAt;                      /* attack animation */
    int swingDx, swingDy;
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
static int myWeapon, myHead;
static int tappedId = -1;                /* touch: tapped player shows their name */
static Uint32 tappedAt;
static Uint32 myCombatAt, mySwingAt;
static int mySwingDx, mySwingDy;
#define BAR_MS 4000                      /* health bars stay this long after a fight */
#define SWING_MS 360

#define SPLAT_MS 1100
#define MAX_SPLATS 16
static struct {
    int kind;                            /* 0 player (you included), 1 NPC */
    int id;
    int amount;                          /* 0 = a miss */
    Uint32 at;
} splats[MAX_SPLATS];

void hitsplat_add(int kind, int id, int amount) {
    int slot = 0;                        /* reuse the oldest */
    for (int i = 1; i < MAX_SPLATS; i++) {
        if (splats[i].at < splats[slot].at)
            slot = i;
    }
    splats[slot].kind = kind;
    splats[slot].id = id;
    splats[slot].amount = amount;
    splats[slot].at = SDL_GetTicks() | 1;
}

void players_clear(void) {
    memset(others, 0, sizeof(others));
    memset(splats, 0, sizeof(splats));
    diedAt = 0;
    myCombatAt = mySwingAt = 0;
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
    s->weapon = s->head = 0;
    if (n > 8)
        sscanf(w[8], "%d,%d", &s->weapon, &s->head);
}

/* touch screens have no hover: tapping a player shows their name */
int players_tapAt(int x, int y) {
    for (int i = 0; i < MAX_OTHERS; i++) {
        if (others[i].used && others[i].x == x && others[i].y == y) {
            tappedId = others[i].id;
            tappedAt = SDL_GetTicks();
            return 1;
        }
    }
    return 0;
}

void players_setMyWorn(int weapon, int head) {
    myWeapon = weapon;
    myHead = head;
}

static int isMe(int id) { return id == *(yourPlayer->playerId); }

/* a fight involving a player: shows their health bar for a while */
void players_inCombat(int id) {
    if (isMe(id)) {
        myCombatAt = SDL_GetTicks();
        return;
    }
    Shown* s = byId(id);
    if (s)
        s->combatAt = SDL_GetTicks();
}

/* the attack animation, towards the tile (tx, ty) */
void players_swing(int id, int tx, int ty) {
    int px, py;
    Shown* s = NULL;
    if (isMe(id)) {
        px = *(yourPlayer->absX);
        py = *(yourPlayer->absY);
    } else if ((s = byId(id)) != NULL) {
        px = s->x;
        py = s->y;
    } else {
        return;
    }
    int dx = tx > px ? 1 : tx < px ? -1 : 0, dy = ty > py ? 1 : ty < py ? -1 : 0;
    if (s) {
        s->swingAt = SDL_GetTicks() | 1;
        s->swingDx = dx;
        s->swingDy = dy;
    } else {
        mySwingAt = SDL_GetTicks() | 1;
        mySwingDx = dx;
        mySwingDy = dy;
    }
    players_inCombat(id);
}

int players_position(int id, int* x, int* y) {
    if (isMe(id)) {
        *x = *(yourPlayer->absX);
        *y = *(yourPlayer->absY);
        return 1;
    }
    Shown* s = byId(id);
    if (s == NULL)
        return 0;
    *x = s->x;
    *y = s->y;
    return 1;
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
    if (dmg == 0)
        return;                          /* just healing: no splat */
    hitsplat_add(0, id, dmg < 0 ? 0 : dmg);   /* -1 = a miss: a blue 0 */
    players_inCombat(id);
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

/* A simple swing: the player leans in towards what they're hitting and a
 * white arc sweeps across in front of them. */
static void drawPlayer(SDL_Rect r, const char* look, int weapon, int head, Uint32 swingAt, int dx, int dy) {
    Uint32 t = swingAt ? SDL_GetTicks() - swingAt : SWING_MS;
    int swinging = t < SWING_MS;
    if (swinging) {
        int lean = t < SWING_MS / 2 ? (int)(t * 5 / (SWING_MS / 2)) : (int)((SWING_MS - t) * 5 / (SWING_MS / 2));
        r.x += dx * lean;
        r.y += dy * lean;
    }
    SDL_RenderCopy(uiRenderer, avatar_texture(look), NULL, &r);
    SDL_Texture* hat = items_worn(head);
    if (hat)
        SDL_RenderCopy(uiRenderer, hat, NULL, &r);
    SDL_Texture* sword = items_worn(weapon);
    if (sword && !(swinging && t > SWING_MS / 4 && t < SWING_MS * 3 / 4))
        SDL_RenderCopy(uiRenderer, sword, NULL, &r);
    if (swinging && t > SWING_MS / 4 && t < SWING_MS * 3 / 4) {
        /* the arc: a few strokes on the side facing the target */
        int cx = r.x + TILE_SIZE / 2 + dx * 14, cy = r.y + TILE_SIZE / 2 + dy * 14;
        int px = -dy, py = dx;           /* across the swing */
        if (px == 0 && py == 0) { px = 1; }
        Uint32 col = weapon ? 0xf0f4ffff : 0xffe8a0ff;
        for (int k = -1; k <= 1; k++) {
            int ox = dx * k * 2, oy = dy * k * 2;
            ui_line(cx - px * 10 + ox, cy - py * 10 + oy, cx + px * 10 + ox + dx * 3, cy + py * 10 + oy + dy * 3, col);
        }
        if (weapon) {                    /* the blade, out in front */
            ui_line(r.x + TILE_SIZE / 2, r.y + TILE_SIZE / 2 + 4, cx + px * 6, cy + py * 6, 0xc8cdd7ff);
            ui_line(r.x + TILE_SIZE / 2 + 1, r.y + TILE_SIZE / 2 + 4, cx + px * 6 + 1, cy + py * 6, 0x404040ff);
        }
    }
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
        drawPlayer(tileRect(others[i].x, others[i].y), others[i].look, others[i].weapon, others[i].head,
                   others[i].swingAt, others[i].swingDx, others[i].swingDy);
    }
    if (*(yourPlayer->absX) >= 0)
        drawPlayer(tileRect(*(yourPlayer->absX), *(yourPlayer->absY)), myLook, myWeapon, myHead,
                   mySwingAt, mySwingDx, mySwingDy);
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
    int cx = tile.x + TILE_SIZE / 2 + (nth % 2 ? 9 : 0), cy = tile.y + 20 + (nth / 2) * 6;   /* on the body; the head stays visible */
    /* a blob with a dark rim: red for a hit, blue for a miss */
    static const int rows[16] = {5, 8, 9, 10, 11, 11, 11, 11, 11, 11, 11, 11, 10, 9, 8, 5};
    Uint32 fill = amount > 0 ? 0xc8101aff : 0x2050d0ff;   /* red hit, blue miss */
    Uint32 rim = amount > 0 ? 0x3a0000ff : 0x001040ff;
    for (int r = 0; r < 16; r++) {
        int half = rows[r];
        ui_fill((SDL_Rect){cx - half - 1, cy - 8 + r, 2 * half + 2, 1}, rim);
    }
    for (int r = 1; r < 15; r++) {
        int half = rows[r] - 1;
        ui_fill((SDL_Rect){cx - half - 1, cy - 8 + r, 2 * half + 2, 1}, fill);
    }
    int w = ui_textWidth(UI_FONT_NORMAL, num), h = ui_fontHeight(UI_FONT_NORMAL);
    ui_text(UI_FONT_NORMAL, cx - w / 2 + 1, cy - h / 2 + 1, 0x000000ff, num);
    ui_text(UI_FONT_NORMAL, cx - w / 2, cy - h / 2, 0xffffffff, num);
}

void hitsplat_draw(int kind, int id, SDL_Rect tile) {
    Uint32 now = SDL_GetTicks();
    int nth = 0;
    for (int i = 0; i < MAX_SPLATS; i++) {
        if (splats[i].at && splats[i].kind == kind && splats[i].id == id && now - splats[i].at < SPLAT_MS)
            splat(tile, splats[i].amount, nth++);
    }
}

void healthbar_draw(SDL_Rect tile, int hp, int maxHp) { healthBar(tile, hp, maxHp); }

static int showBar(Uint32 at) { return at && SDL_GetTicks() - at < BAR_MS; }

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
        if (showBar(s->combatAt))
            healthBar(r, s->hp, s->maxHp);
        hitsplat_draw(0, s->id, r);
        int used = chatVisible(s->chat, s->chatAt) ? label(r, s->chat, UI_YELLOW, 6) : 0;
        int tapped = s->id == tappedId && SDL_GetTicks() - tappedAt < 3000;
        if ((s->x % MAP_WIDTH == hoverX && s->y % MAP_HEIGHT == hoverY) || tapped)
            label(r, s->name, UI_TEXT, 6 + used);
    }
    if (*(yourPlayer->absX) >= 0) {
        SDL_Rect me = tileRect(*(yourPlayer->absX), *(yourPlayer->absY));
        if (showBar(myCombatAt))
            healthBar(me, myHp, myMaxHp);
        hitsplat_draw(0, *(yourPlayer->playerId), me);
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
