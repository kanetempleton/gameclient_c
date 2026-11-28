#ifndef H_CLIENT_ITEMS
#define H_CLIENT_ITEMS
#include "SDL2/SDL.h"
/* Items: names, pictures and bonuses. Same ids as the server's table
 * (server/game/world/Items.c). */

enum { SLOT_HEAD = 0, SLOT_TORSO, SLOT_LEGS, SLOT_FEET, SLOT_HANDS, SLOT_WEAPON, SLOT_SHIELD, EQUIP_SLOTS };

typedef struct {
    int id;
    const char* name;
    int slot;              /* equipment slot, or -1 */
    int damage, accuracy, def;
    const char* examine;
} ItemInfo;

const ItemInfo* items_get(int id);
SDL_Texture* items_icon(int id);       /* inventory picture */
SDL_Texture* items_worn(int id);       /* drawn over a player wearing it (NULL if none) */
#endif
