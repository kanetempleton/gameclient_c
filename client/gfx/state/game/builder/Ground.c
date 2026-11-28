#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Items.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Items lying on the ground in your chunk (578 here, 579 gone). Click one
 * to walk over and pick it up. */

#define MAX_GROUND 64

static struct {
    int id, item, amount, x, y;
} items[MAX_GROUND];

void ground_clear(void) { memset(items, 0, sizeof(items)); }

void ground_onItem(char** w, int n) {
    if (n < 6)
        return;
    int id = atoi(w[1]), slot = -1;
    for (int i = 0; i < MAX_GROUND; i++) {
        if (items[i].id == id || (slot < 0 && items[i].id == 0))
            slot = i;
        if (items[i].id == id)
            break;
    }
    if (slot < 0)
        return;
    items[slot].id = id;
    items[slot].item = atoi(w[2]);
    items[slot].amount = atoi(w[3]);
    items[slot].x = atoi(w[4]);
    items[slot].y = atoi(w[5]);
}

void ground_onGone(int id) {
    for (int i = 0; i < MAX_GROUND; i++) {
        if (items[i].id == id)
            items[i].id = 0;
    }
}

static int inMyChunk(int x, int y) {
    int px = *(yourPlayer->absX), py = *(yourPlayer->absY);
    return x / MAP_WIDTH == px / MAP_WIDTH && y / MAP_HEIGHT == py / MAP_HEIGHT;
}

int ground_at(int x, int y) {
    for (int i = MAX_GROUND - 1; i >= 0; i--) {
        if (items[i].id && items[i].x == x && items[i].y == y)
            return items[i].id;
    }
    return 0;
}

int ground_pos(int id, int* x, int* y, int* item) {
    for (int i = 0; i < MAX_GROUND; i++) {
        if (items[i].id == id) {
            *x = items[i].x;
            *y = items[i].y;
            if (item)
                *item = items[i].item;
            return 1;
        }
    }
    return 0;
}

void ground_render(void) {
    /* forget items in chunks we've left */
    static int lastSec = -1;
    int sec = computeMapDataSection(*(yourPlayer->absX), *(yourPlayer->absY));
    if (sec != lastSec) {
        lastSec = sec;
        for (int i = 0; i < MAX_GROUND; i++) {
            if (items[i].id && !inMyChunk(items[i].x, items[i].y))
                items[i].id = 0;
        }
    }
    for (int i = 0; i < MAX_GROUND; i++) {
        if (!items[i].id || !inMyChunk(items[i].x, items[i].y))
            continue;
        SDL_Rect r = {TILE_SIZE * (items[i].x % MAP_WIDTH) + 4, TILE_SIZE * (items[i].y % MAP_HEIGHT) + 6, 24, 24};
        SDL_RenderCopy(uiRenderer, items_icon(items[i].item), NULL, &r);
    }
}
