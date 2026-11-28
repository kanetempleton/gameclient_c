#ifndef H_BUILDER
#define H_BUILDER
/* The in-game builder: map editor, pixel art editor (new tiles and NPCs),
 * NPC placing, dialogue editor/player and the world map. */
#include "SDL2/SDL.h"

/* screen layout (matches the original game frame) */
#define VIEW_W 448              /* map area: 14 x 12 tiles of 32px */
#define VIEW_H 384
#define PANEL_X 448             /* control panel, bottom right */
#define PANEL_Y 384
#define PANEL_W 192
#define PANEL_H 192
#define CHATBOX_Y 384           /* info/chat box, bottom left */

/* ---- Builder.c: map editor + control panel ---- */
void builder_init(void);
void builder_reset(void);
int builder_isEditing(void);
void builder_setEditing(int on);
void builder_onChunkStatus(int section, int canEdit, int reason, int isAdmin, const char* builtBy);
void builder_onMapLoaded(void);
void builder_onResult(int ok, const char* kind, int id, const char* msg);
int builder_allowMove(int x, int y);     /* 0 = don't walk there (unsaved edits) */
int builder_currentSection(void);
void builder_renderMapLayer(void);       /* grid, painting, NPC clicks */
void builder_renderOverlays(void);       /* popups and full-window tools, last */
int builder_modalOpen(void);
void builder_openEditor(int npcs);       /* 0: map editor, 1: NPC editor */
void builder_selectTile(int id);
void builder_selectNpcType(int id);
int builder_takeDialogueRequest(int key); /* 1 if we asked for it to edit it */

/* ---- Npcs.c: NPCs in the current chunk ---- */
typedef struct {
    int used;
    int key, type, x, y, level;
    int hp, maxHp;                       /* known once it's been in a fight */
    Uint32 combatAt, lungeAt;
    int lungeDx, lungeDy;
    int options[2];
    int hasDialogue, canManage;
    char placedBy[13];
    char name[25];
} ScreenNpc;
#define MAX_SCREEN_NPCS 64
void npcs_clear(void);
void npcs_onHere(char** w, int n);
void npcs_onGone(int key);
ScreenNpc* npcs_get(int key);
ScreenNpc* npcs_atTile(int x, int y);    /* world tile coordinates */
int npcs_count(void);
ScreenNpc* npcs_slot(int i);
void npcs_render(void);
void npcs_click(ScreenNpc* n);           /* talk / attack */

/* ---- PixelEditor.c ---- */
enum { PIXEL_TILE = 0, PIXEL_NPC = 1 };
void pixelEditor_open(int kind);
void pixelEditor_openEdit(int kind, int id);   /* edit an existing tile / NPC type */
int pixelEditor_isOpen(void);
void pixelEditor_render(void);
void pixelEditor_onResult(int ok, const char* kind, int id, const char* msg);

/* ---- Dialogue.c: guided editor + in-game dialogue box ---- */
void dialogueEditor_openForSpawn(int npcType, int x, int y);
void dialogueEditor_openForNpc(int key, const char* current);
int dialogueEditor_isOpen(void);
void dialogueEditor_render(void);
void dialogueEditor_onResult(int ok, const char* kind, int id, const char* msg);
void dialogue_onReceived(int key, char* data);
int dialogueBox_isOpen(void);
void dialogueBox_close(void);
void dialogueBox_render(void);

/* ---- Players.c: you and the other players in your chunk ---- */
void players_clear(void);
void players_onHere(char** w, int n);    /* 533 id x y name look */
void players_onGone(int id);             /* 534 id */
void players_onChat(const char* name, const char* text);
void players_setMyLook(const char* look);
void players_setMyHealth(int hp, int maxHp);
void players_onHit(char** w, int n);     /* 575 id damage hp maxhp */
void players_onDied(void);               /* 576 */
void players_setMyWorn(int weapon, int head);
void players_inCombat(int id);           /* shows their health bar for a while */
void players_swing(int id, int tx, int ty);
int players_position(int id, int* x, int* y);
int players_tapAt(int x, int y);         /* touch: show that player's name */
void hitsplat_add(int kind, int id, int amount);   /* kind 0 player, 1 NPC; 0 = a miss */
void hitsplat_draw(int kind, int id, SDL_Rect tile);
void healthbar_draw(SDL_Rect tile, int hp, int maxHp);

/* ---- Combat (Npcs.c) and items on the ground (Ground.c) ---- */
void combat_onAnim(char** w, int n);     /* 590 */
void npcs_onHit(char** w, int n);        /* 591 */
void npcs_renderLabels(void);
void ground_onItem(char** w, int n);     /* 578 id item amount x y */
void ground_onGone(int id);              /* 579 */
void ground_clear(void);
void ground_render(void);
int ground_at(int x, int y);             /* id of an item lying there, or 0 */
int ground_pos(int id, int* x, int* y, int* item);
const char* players_myLook(void);
void players_render(void);               /* sprites */
void players_renderLabels(void);         /* chat above heads, hover names */
int players_count(void);
int players_at(int i, int* x, int* y);   /* 0 if the slot is empty */

/* ---- Walk.c: click to walk ---- */
void walk_to(int wx, int wy);            /* world tile; does nothing if you can't stand there */
void walk_toNpc(ScreenNpc* n, int attack); /* walk next to it, then talk (or attack) */
void walk_toGround(int groundId);        /* walk to an item, then pick it up */
void walk_stop(void);
int walk_stepReady(void);                /* walking speed limit (slower in water) */
void walk_noteStep(void);
int walk_isActive(void);
void walk_update(void);                  /* every frame */
void walk_render(void);                  /* destination marker */

/* ---- Customize.c: character creator ---- */
void customize_open(int required);
int customize_isOpen(void);
void customize_render(void);

/* ---- Minimap.c ---- */
void minimap_onData(char** w, int n);
void minimap_request(void);
void minimap_reset(void);
int minimap_walkable(int x, int y);      /* -1 if unknown */
void minimap_render(SDL_Rect area);

/* ---- Tabs.c: the HUD menus ---- */
#define MENU_X 448
#define MENU_Y 64
#define MENU_W 192
#define MENU_H 320
void tabs_render(int tab);
void tabs_onInventory(char* data);
void tabs_onStats(char** w, int n);
void tabs_onAccount(char** w, int n);
void tabs_onPmList(char* data);
void tabs_onPmHistory(char** w, int n);
void tabs_onPmNew(char** w, int n);
void tabs_onPlayerExists(char** w, int n);
void tabs_onResult(int ok, const char* kind, const char* msg);
int tabs_unreadMessages(void);
void tabs_reset(void);
void tabs_onEquipment(char* data);
void tabs_onXp(char** w, int n);
void tabs_onQuest(int quest, int state);
void builder_renderSettings(SDL_Rect area); /* the map editor controls, in the wrench tab */

/* ---- WorldMap.c ---- */
void worldMap_open(void);
int worldMap_isOpen(void);
void worldMap_render(void);
void worldMap_onMessage(char** w, int n);
#endif
