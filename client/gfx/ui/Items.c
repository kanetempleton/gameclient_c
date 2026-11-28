#include "Items.h"
#include "UI.h"
#include "Library.h"
#include <stdio.h>

static const ItemInfo items[] = {
    {1, "Dollar Bill",      -1,          0, 0, 0, "The currency of this world."},
    {2, "Sword",            SLOT_WEAPON, 2, 2, 0, "A trusty sword from the Tour Guide."},
    {3, "Raccoon Tail",     -1,          0, 0, 0, "A stripy raccoon tail. The Tour Guide wants it."},
    {4, "Raccoon Tail Hat", SLOT_HEAD,   0, 0, 1, "A cosy hat made from a raccoon tail."},
};
#define NUM_ITEMS (int)(sizeof(items) / sizeof(items[0]))

const ItemInfo* items_get(int id) {
    for (int i = 0; i < NUM_ITEMS; i++) {
        if (items[i].id == id)
            return &items[i];
    }
    return NULL;
}

#define MAX_ITEM_ID 64
static SDL_Texture* icons[MAX_ITEM_ID];
static SDL_Texture* worn[MAX_ITEM_ID];
static int triedIcon[MAX_ITEM_ID], triedWorn[MAX_ITEM_ID];

SDL_Texture* items_icon(int id) {
    if (id <= 0 || id >= MAX_ITEM_ID)
        return lib_placeholder();
    if (!triedIcon[id]) {
        triedIcon[id] = 1;
        char path[64];
        snprintf(path, sizeof(path), "data/assets/items/%d.png", id);
        icons[id] = ui_loadTexture(path);
    }
    return icons[id] ? icons[id] : lib_placeholder();
}

SDL_Texture* items_worn(int id) {
    if (id <= 0 || id >= MAX_ITEM_ID)
        return NULL;
    if (!triedWorn[id]) {
        triedWorn[id] = 1;
        char path[64];
        snprintf(path, sizeof(path), "data/assets/items/worn/%d.png", id);
        worn[id] = ui_loadTexture(path);
    }
    return worn[id];
}
