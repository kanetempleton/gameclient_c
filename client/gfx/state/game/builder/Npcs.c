#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NPCs in the chunk the player is standing in. The server sends them when
 * a chunk loads (530 = here, 531 = gone); keyed by their spawn key. */

static ScreenNpc list[MAX_SCREEN_NPCS];

void npcs_clear(void) {
    memset(list, 0, sizeof(list));
}

ScreenNpc* npcs_get(int key) {
    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        if (list[i].used && list[i].key == key)
            return &list[i];
    }
    return NULL;
}

/* 530 key type x y lvl ops hasDialogue canManage placedBy name */
void npcs_onHere(char** w, int n) {
    if (n < 11)
        return;
    int key = atoi(w[1]);
    ScreenNpc* s = npcs_get(key);
    for (int i = 0; s == NULL && i < MAX_SCREEN_NPCS; i++) {
        if (!list[i].used)
            s = &list[i];
    }
    if (s == NULL)
        return;
    ScreenNpc keep = *s;                 /* an update (it moved): keep its fight state */
    int same = s->used && s->key == key;
    memset(s, 0, sizeof(*s));
    if (same) {
        s->hp = keep.hp;
        s->maxHp = keep.maxHp;
        s->combatAt = keep.combatAt;
    }
    s->used = 1;
    s->key = key;
    s->type = atoi(w[2]);
    s->x = atoi(w[3]);
    s->y = atoi(w[4]);
    s->level = atoi(w[5]);
    s->options[0] = w[6][0] == '1';
    s->options[1] = w[6][0] && w[6][1] == '1';
    s->hasDialogue = atoi(w[7]);
    s->canManage = atoi(w[8]);
    snprintf(s->placedBy, sizeof(s->placedBy), "%s", w[9]);
    snprintf(s->name, sizeof(s->name), "%s", w[10]);
}

void npcs_onGone(int key) {
    ScreenNpc* s = npcs_get(key);
    if (s)
        s->used = 0;
}

int npcs_count(void) { return MAX_SCREEN_NPCS; }
ScreenNpc* npcs_slot(int i) { return (i >= 0 && i < MAX_SCREEN_NPCS && list[i].used) ? &list[i] : NULL; }

static int inMyChunk(int x, int y) {
    int px = *(yourPlayer->absX), py = *(yourPlayer->absY);
    return x / MAP_WIDTH == px / MAP_WIDTH && y / MAP_HEIGHT == py / MAP_HEIGHT;
}

ScreenNpc* npcs_atTile(int x, int y) {
    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        if (list[i].used && list[i].x == x && list[i].y == y)
            return &list[i];
    }
    return NULL;
}

#define LUNGE_MS 320

/* 591 key damage hp maxhp (damage 0 = a miss) */
void npcs_onHit(char** w, int n) {
    if (n < 5)
        return;
    ScreenNpc* s = npcs_get(atoi(w[1]));
    if (s == NULL)
        return;
    s->hp = atoi(w[3]);
    s->maxHp = atoi(w[4]);
    s->combatAt = SDL_GetTicks() | 1;
    hitsplat_add(1, s->key, atoi(w[2]));
}

/* 590 p attacker target (a player hits an NPC) / n attacker target (an NPC hits a player) */
void combat_onAnim(char** w, int n) {
    if (n < 4)
        return;
    int attacker = atoi(w[2]), target = atoi(w[3]);
    if (w[1][0] == 'p') {
        ScreenNpc* s = npcs_get(target);
        if (s) {
            players_swing(attacker, s->x, s->y);
            s->combatAt = SDL_GetTicks() | 1;
        }
    } else {
        ScreenNpc* s = npcs_get(attacker);
        int px, py;
        if (s && players_position(target, &px, &py)) {
            s->lungeAt = SDL_GetTicks() | 1;
            s->lungeDx = px > s->x ? 1 : px < s->x ? -1 : 0;
            s->lungeDy = py > s->y ? 1 : py < s->y ? -1 : 0;
            s->combatAt = SDL_GetTicks() | 1;
            players_inCombat(target);
        }
    }
}

static SDL_Rect npcRect(ScreenNpc* s) {
    SDL_Rect r = {TILE_SIZE * (s->x % MAP_WIDTH), TILE_SIZE * (s->y % MAP_HEIGHT), TILE_SIZE, TILE_SIZE};
    return r;
}

void npcs_render(void) {
    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        ScreenNpc* s = &list[i];
        if (!s->used || !inMyChunk(s->x, s->y))
            continue;
        SDL_Rect r = npcRect(s);
        Uint32 t = s->lungeAt ? SDL_GetTicks() - s->lungeAt : LUNGE_MS;
        if (t < LUNGE_MS) {              /* a quick hop towards whoever it's biting */
            int d = t < LUNGE_MS / 2 ? (int)(t * 8 / (LUNGE_MS / 2)) : (int)((LUNGE_MS - t) * 8 / (LUNGE_MS / 2));
            r.x += s->lungeDx * d;
            r.y += s->lungeDy * d - (d > 3 ? 2 : 0);
        }
        SDL_RenderCopy(uiRenderer, npcTypes_texture(s->type), NULL, &r);
    }
}

/* names (drawn over players), health bars (only during a fight) and hitsplats */
void npcs_renderLabels(void) {
    /* names on top of all NPCs, kept inside the map area */
    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        ScreenNpc* s = &list[i];
        if (!s->used || !inMyChunk(s->x, s->y))
            continue;
        char label[48];
        if (s->level > 0)
            snprintf(label, sizeof(label), "%s (lvl %d)", s->name, s->level);
        else
            snprintf(label, sizeof(label), "%s", s->name);     /* level 0: no level shown */
        int w = ui_textWidth(UI_FONT_SMALL, label);
        int x = TILE_SIZE * (s->x % MAP_WIDTH) + TILE_SIZE / 2 - w / 2;
        int y = TILE_SIZE * (s->y % MAP_HEIGHT) - 13;
        if (s->combatAt && SDL_GetTicks() - s->combatAt < 4000)
            y -= 6;                        /* room for its health bar */
        if (x < 1) x = 1;
        if (x + w > VIEW_W - 1) x = VIEW_W - 1 - w;
        if (y < 1) y = TILE_SIZE * (s->y % MAP_HEIGHT) + TILE_SIZE + 1;
        ui_text(UI_FONT_SMALL, x + 1, y + 1, 0x000000ff, label);
        ui_text(UI_FONT_SMALL, x, y, UI_CYAN, label);
    }

    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        ScreenNpc* s = &list[i];
        if (!s->used || !inMyChunk(s->x, s->y))
            continue;
        SDL_Rect r = npcRect(s);
        if (s->combatAt && SDL_GetTicks() - s->combatAt < 4000 && s->maxHp > 0)
            healthbar_draw(r, s->hp, s->maxHp);
        hitsplat_draw(1, s->key, r);
    }
}

void npcs_click(ScreenNpc* n) {
    if (n->options[0]) {
        net_talkTo(n->key);
    } else if (n->options[1]) {
        net_attack(n->key);
    } else {
        ui_toast(1, "%s ignores you.", n->name);
    }
}
