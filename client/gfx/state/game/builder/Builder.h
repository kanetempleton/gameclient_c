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
void builder_renderPanel(void);          /* the control panel area */
void builder_renderOverlays(void);       /* popups and full-window tools, last */
int builder_modalOpen(void);
void builder_selectTile(int id);
void builder_selectNpcType(int id);
int builder_takeDialogueRequest(int key); /* 1 if we asked for it to edit it */

/* ---- Npcs.c: NPCs in the current chunk ---- */
typedef struct {
    int used;
    int key, type, x, y, level;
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

/* ---- WorldMap.c ---- */
void worldMap_open(void);
int worldMap_isOpen(void);
void worldMap_render(void);
void worldMap_onMessage(char** w, int n);
#endif
