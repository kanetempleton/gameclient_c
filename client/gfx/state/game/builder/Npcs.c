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
    memset(s, 0, sizeof(*s));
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

void npcs_render(void) {
    for (int i = 0; i < MAX_SCREEN_NPCS; i++) {
        ScreenNpc* s = &list[i];
        if (!s->used || !inMyChunk(s->x, s->y))
            continue;
        SDL_Rect r = {TILE_SIZE * (s->x % MAP_WIDTH), TILE_SIZE * (s->y % MAP_HEIGHT), TILE_SIZE, TILE_SIZE};
        SDL_RenderCopy(uiRenderer, npcTypes_texture(s->type), NULL, &r);
    }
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
        if (x < 1) x = 1;
        if (x + w > VIEW_W - 1) x = VIEW_W - 1 - w;
        if (y < 1) y = TILE_SIZE * (s->y % MAP_HEIGHT) + TILE_SIZE + 1;
        ui_text(UI_FONT_SMALL, x + 1, y + 1, 0x000000ff, label);
        ui_text(UI_FONT_SMALL, x, y, UI_CYAN, label);
    }
}

void npcs_click(ScreenNpc* n) {
    if (n->options[0]) {
        net_talkTo(n->key);
    } else if (n->options[1]) {
        ui_toast(0, "You can't fight %s yet - combat hasn't been built.", n->name);
    } else {
        ui_toast(1, "%s ignores you.", n->name);
    }
}
