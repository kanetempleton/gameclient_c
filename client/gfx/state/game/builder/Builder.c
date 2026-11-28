#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../ui/Items.h"
#include "../../../../net/communication/BuilderNet.h"
#include "../../../../net/communication/SendMessage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The map editor.
 *
 * Painting happens on the map you see; nothing is sent until Save. The
 * server decides who may edit a chunk (562 "chunk status"): anyone on a
 * blank chunk, the builder on their own chunk, admins anywhere. */

enum { TOOL_PAINT = 0, TOOL_FILL = 1, TOOL_PICK = 2 };
enum { MODE_TILES = 0, MODE_NPCS = 1 };
enum { RIGHTS_BLANK = 0, RIGHTS_YOURS = 1, RIGHTS_ADMIN = 2, RIGHTS_LOCKED = 3 };

#define MAP_CHARS (MAP_WIDTH * MAP_HEIGHT * 3)

static struct {
    int editing;
    int haveStatus;
    int section, canEdit, rights, isAdmin;
    char builtBy[13];
    int tile;
    int tool;
    int mode;
    int dirty;
    char base[MAP_CHARS + 1];
    UIDropList tileDrop, npcDrop;
    int npcType;
    int placing;
    int stroke, lastCX, lastCY;
    int promptOpen, promptX, promptY;
    int managerKey, confirmRemove;
    int awaitDialogueKey;
    int saving;
    int confirmExit;
    int brush;                         /* map paint size: 1, 2 or 3 tiles */
    int deleting;                      /* NPC editor: clicking an NPC removes it */
    int npcMenuKey;                    /* touch: Talk / Attack menu for this NPC (0 = none) */
} B;

void builder_init(void) {
    static int done = 0;
    if (done)
        return;
    done = 1;
    memset(&B, 0, sizeof(B));
    B.tile = 10;                       /* grass */
    B.brush = 1;
    B.npcType = -1;
    B.managerKey = -1;
    B.awaitDialogueKey = -1;
}

void builder_reset(void) {
    int tile = B.tile, npc = B.npcType;
    memset(&B, 0, sizeof(B));
    B.tile = tile ? tile : 10;
    B.brush = 1;
    B.npcType = npc;
    B.managerKey = -1;
    B.awaitDialogueKey = -1;
    npcs_clear();
    ground_clear();
    dialogueBox_close();
    net_resetQueues();
    lib_resetRequests();
}

int builder_isEditing(void) { return B.editing; }
int builder_currentSection(void) { return B.section; }

static char* mapData(void) {
    if (mainGUI == NULL || mainGUI->gameState == NULL || mainGUI->gameState->gameMap == NULL)
        return NULL;
    return mainGUI->gameState->gameMap->mapstring;
}

static void revert(void) {
    char* m = mapData();
    if (m && B.base[0])
        memcpy(m, B.base, MAP_CHARS);
    B.dirty = 0;
}

void builder_setEditing(int on) {
    walk_stop();
    if (!on && B.dirty)
        revert();
    B.editing = on;
    B.placing = 0;
    B.deleting = 0;
    B.promptOpen = 0;
    B.managerKey = -1;
    B.confirmExit = 0;
    B.stroke = 0;
    ui_dropListClose(&B.tileDrop);
    ui_dropListClose(&B.npcDrop);
    if (on && !B.canEdit && B.haveStatus)
        ui_toast(0, B.builtBy[0] && strcmp(B.builtBy, "-") ? "This chunk was built by %s. Only admins can edit it - find a blank chunk to build on!"
                                                           : "This chunk is part of the original world. Find a blank chunk to build on!", B.builtBy);
}

void builder_openEditor(int npcs) {
    B.mode = npcs ? MODE_NPCS : MODE_TILES;
    builder_setEditing(1);
}

static int mayEditThing(const char* creator) {
    return B.isAdmin || (creator[0] && strcmp(creator, "-") != 0 && strcmp(creator, yourPlayer->playerName) == 0);
}

void builder_selectTile(int id) {
    B.tile = id;
    B.tool = TOOL_PAINT;
    B.mode = MODE_TILES;
}

void builder_selectNpcType(int id) {
    B.npcType = id;
    B.mode = MODE_NPCS;
}

int builder_takeDialogueRequest(int key) {
    if (B.awaitDialogueKey == key) {
        B.awaitDialogueKey = -1;
        return 1;
    }
    return 0;
}

void builder_onChunkStatus(int section, int canEdit, int rights, int isAdmin, const char* builtBy) {
    if (section != B.section) {
        /* walked (or travelled) into another chunk */
        npcs_clear();
        ground_clear();
        dialogueBox_close();
        B.placing = 0;
        B.promptOpen = 0;
        B.managerKey = -1;
        B.stroke = 0;
    }
    B.haveStatus = 1;
    B.section = section;
    B.canEdit = canEdit;
    B.rights = rights;
    B.isAdmin = isAdmin;
    snprintf(B.builtBy, sizeof(B.builtBy), "%s", builtBy);
}

void builder_onMapLoaded(void) {
    char* m = mapData();
    if (m == NULL)
        return;
    if (B.dirty && strncmp(m, B.base, MAP_CHARS) != 0 && !B.saving)
        ui_toast(0, "Someone else just saved this chunk, so your unsaved edits were replaced.");
    memcpy(B.base, m, MAP_CHARS);
    B.base[MAP_CHARS] = '\0';
    B.dirty = 0;
}

void builder_onResult(int ok, const char* kind, int id, const char* msg) {
    if (strcmp(kind, "pm") == 0 || strcmp(kind, "password") == 0) {
        tabs_onResult(ok, kind, msg);      /* shown inside the tab */
        return;
    }
    if (strcmp(kind, "tile") == 0 || strcmp(kind, "npc") == 0) {
        pixelEditor_onResult(ok, kind, id, msg);
        return;
    }
    if ((strcmp(kind, "spawn") == 0 || strcmp(kind, "dialogue") == 0) && dialogueEditor_isOpen()) {
        dialogueEditor_onResult(ok, kind, id, msg);
        if (!ok)
            return;                    /* the editor shows the problem */
    }
    if (strcmp(kind, "wait") == 0) {
        pixelEditor_onResult(ok, kind, id, msg);
        dialogueEditor_onResult(ok, kind, id, msg);
        B.saving = 0;
    }
    if (strcmp(kind, "map") == 0) {
        B.saving = 0;
        if (ok)
            B.dirty = 0;
    }
    if (strcmp(kind, "remove") == 0 && ok)
        B.managerKey = -1;
    if (strcmp(kind, "spawn") == 0 && ok)
        B.placing = 0;
    ui_toast(ok, "%s", msg);
}

int builder_allowMove(int x, int y) {
    if (builder_modalOpen())
        return 0;
    if (B.editing && B.dirty && x >= 0 && y >= 0 &&
        (x / MAP_WIDTH != *(yourPlayer->absX) / MAP_WIDTH || y / MAP_HEIGHT != *(yourPlayer->absY) / MAP_HEIGHT)) {
        ui_toast(0, "Save or revert your edits before leaving this chunk.");
        return 0;
    }
    return 1;
}

int builder_modalOpen(void) {
    return pixelEditor_isOpen() || dialogueEditor_isOpen() || worldMap_isOpen() || customize_isOpen();
}

/* ---------------- map cells ---------------- */

static int cellTile(int cx, int cy) {
    char* m = mapData();
    if (m == NULL || cx < 0 || cy < 0 || cx >= MAP_WIDTH || cy >= MAP_HEIGHT)
        return -1;
    char code[4] = {m[3 * (cy * MAP_WIDTH + cx)], m[3 * (cy * MAP_WIDTH + cx) + 1], m[3 * (cy * MAP_WIDTH + cx) + 2], '\0'};
    return (int)strtol(code, NULL, 36);
}

static void setCell(int cx, int cy, int id) {
    static const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    char* m = mapData();
    if (m == NULL || cx < 0 || cy < 0 || cx >= MAP_WIDTH || cy >= MAP_HEIGHT || cellTile(cx, cy) == id)
        return;
    char* p = m + 3 * (cy * MAP_WIDTH + cx);
    p[0] = digits[(id / 1296) % 36];
    p[1] = digits[(id / 36) % 36];
    p[2] = digits[id % 36];
    B.dirty = strncmp(m, B.base, MAP_CHARS) != 0;
}

/* the brush: a square of B.brush tiles around (cx, cy) */
static void brushAt(int cx, int cy) {
    int lo = -(B.brush - 1) / 2, hi = B.brush / 2;
    for (int dy = lo; dy <= hi; dy++)
        for (int dx = lo; dx <= hi; dx++)
            setCell(cx + dx, cy + dy, B.tile);
}

static void paintLine(int x0, int y0, int x1, int y1) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (1) {
        brushAt(x0, y0);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void floodFill(int cx, int cy) {
    int from = cellTile(cx, cy);
    if (from < 0 || from == B.tile)
        return;
    int stack[MAP_WIDTH * MAP_HEIGHT * 4][2];
    int sp = 0;
    stack[sp][0] = cx;
    stack[sp][1] = cy;
    sp++;
    while (sp > 0) {
        sp--;
        int x = stack[sp][0], y = stack[sp][1];
        if (cellTile(x, y) != from)
            continue;
        setCell(x, y, B.tile);
        int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
        for (int i = 0; i < 4; i++) {
            if (cellTile(nb[i][0], nb[i][1]) == from && sp < MAP_WIDTH * MAP_HEIGHT * 4) {
                stack[sp][0] = nb[i][0];
                stack[sp][1] = nb[i][1];
                sp++;
            }
        }
    }
}

/* ---------------- the map layer ---------------- */

static int worldX(int cx) { return (*(yourPlayer->absX) / MAP_WIDTH) * MAP_WIDTH + cx; }
static int worldY(int cy) { return (*(yourPlayer->absY) / MAP_HEIGHT) * MAP_HEIGHT + cy; }

static void spawnAt(int cx, int cy) {
    LibNpc* t = npcTypes_get(B.npcType);
    if (t == NULL)
        return;
    int x = worldX(cx), y = worldY(cy);
    if (npcs_atTile(x, y)) {
        ui_toast(0, "There's already an NPC on that tile.");
        return;
    }
    if (t->options[0]) {               /* it can talk: offer to write dialogue */
        B.promptOpen = 1;
        B.promptX = x;
        B.promptY = y;
    } else {
        net_spawnNpc(t->id, x, y, "-");
    }
}

static void banner(void) {
    const char* text;
    Uint32 color;
    char buf[128];
    switch (B.rights) {
        case RIGHTS_BLANK:  text = "BLANK CHUNK - anyone can build here"; color = UI_GREEN; break;
        case RIGHTS_YOURS:  text = "YOUR CHUNK - you built this one"; color = UI_GREEN; break;
        case RIGHTS_ADMIN:  text = "ADMIN - you can edit any chunk"; color = UI_YELLOW; break;
        default:
            if (B.builtBy[0] && strcmp(B.builtBy, "-") != 0)
                snprintf(buf, sizeof(buf), "LOCKED - built by %s. Only admins can edit it", B.builtBy);
            else
                snprintf(buf, sizeof(buf), "LOCKED - part of the original world. Admins only");
            text = buf;
            color = UI_RED;
            break;
    }
    SDL_Rect bar = {0, 0, VIEW_W, 20};
    ui_fill(bar, 0x000000b4);
    ui_text(UI_FONT_NORMAL, 6, 3, color, text);
    if (B.dirty)
        ui_text(UI_FONT_NORMAL, VIEW_W - 6 - ui_textWidth(UI_FONT_NORMAL, "unsaved changes"), 3, UI_YELLOW, "unsaved changes");
}

static void managerPopup(void);
static void spawnPrompt(void);

/* Arrows at the edge of the map, beside you, when you stand on an edge
 * tile: tap (or click) one to step into the next chunk. Walking to an
 * edge tile never crosses on its own. Returns 1 if it used the click. */
static int edgeArrows(int mouseIn) {
    int px = *(yourPlayer->absX), py = *(yourPlayer->absY);
    if (px < 0 || py < 0)
        return 0;
    int lx = px % MAP_WIDTH, ly = py % MAP_HEIGHT;
    int t = ui_mobile ? 18 : 14;           /* thicker for fingers */
    struct { int on, dx, dy; SDL_Rect r; } a[4] = {
        {lx == 0,              -1, 0, {0, ly * TILE_SIZE, t, TILE_SIZE}},
        {lx == MAP_WIDTH - 1,   1, 0, {VIEW_W - t, ly * TILE_SIZE, t, TILE_SIZE}},
        {ly == 0,               0, -1, {lx * TILE_SIZE, 0, TILE_SIZE, t}},
        {ly == MAP_HEIGHT - 1,  0, 1, {lx * TILE_SIZE, VIEW_H - t, TILE_SIZE, t}},
    };
    int used = 0;
    Uint32 phase = (SDL_GetTicks() / 120) % 8;
    Uint32 pulse = 70 + 15 * (phase < 4 ? phase : 8 - phase);   /* gently pulsing, see-through */
    for (int i = 0; i < 4; i++) {
        int nx = px + a[i].dx, ny = py + a[i].dy;
        if (!a[i].on || nx < 0 || ny < 0 || minimap_walkable(nx, ny) == 0)
            continue;
        SDL_Rect r = a[i].r;
        int hot = mouseIn && ui_inRect(r, ui.mx, ui.my);
        ui_fill(r, hot ? 0x000000b0 : (pulse & 0xff));
        ui_outline(r, hot ? UI_YELLOW : 0xffffff90);
        /* a chevron pointing out of the map */
        int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        for (int k = 0; k < 3; k++) {
            int s = 5 - k;
            if (a[i].dx)
                ui_line(cx - a[i].dx * 2 + a[i].dx * k, cy - s * 2, cx + a[i].dx * 3 + a[i].dx * k, cy, UI_YELLOW),
                ui_line(cx + a[i].dx * 3 + a[i].dx * k, cy, cx - a[i].dx * 2 + a[i].dx * k, cy + s * 2, UI_YELLOW);
            else
                ui_line(cx - s * 2, cy - a[i].dy * 2 + a[i].dy * k, cx, cy + a[i].dy * 3 + a[i].dy * k, UI_YELLOW),
                ui_line(cx, cy + a[i].dy * 3 + a[i].dy * k, cx + s * 2, cy - a[i].dy * 2 + a[i].dy * k, UI_YELLOW);
        }
        if (mouseIn && ui.pressed && ui_inRect(r, ui.mx, ui.my)) {
            ui_eatClick();
            used = 1;
            walk_stop();
            if (builder_allowMove(nx, ny) && walk_stepReady()) {
                sendUpdatePlayerCoordinatesRequest(nx, ny);
                walk_noteStep();
            }
        }
    }
    return used;
}

/* touch: an NPC you can both talk to and fight asks which */
static void npcMenu(void) {
    ScreenNpc* n = B.npcMenuKey ? npcs_get(B.npcMenuKey) : NULL;
    if (n == NULL) {
        B.npcMenuKey = 0;
        return;
    }
    int sx = TILE_SIZE * (n->x % MAP_WIDTH), sy = TILE_SIZE * (n->y % MAP_HEIGHT);
    SDL_Rect r = {sx + TILE_SIZE / 2 - 70, sy - 104, 140, 100};
    if (r.y < 2) r.y = sy + TILE_SIZE + 4;
    if (r.x < 2) r.x = 2;
    if (r.x + r.w > VIEW_W - 2) r.x = VIEW_W - 2 - r.w;
    ui_pushOverlay(r);
    ui_panel(r);
    ui_textCentered(UI_FONT_NORMAL, (SDL_Rect){r.x, r.y + 4, r.w, 18}, UI_YELLOW, n->name);
    if (ui_button((SDL_Rect){r.x + 8, r.y + 26, r.w - 16, 30}, "Talk")) {
        B.npcMenuKey = 0;
        walk_toNpc(n, 0);
    } else if (ui_button((SDL_Rect){r.x + 8, r.y + 62, r.w - 16, 30}, "Attack")) {
        B.npcMenuKey = 0;
        walk_toNpc(n, 1);
    } else if (ui.pressed && !ui_inRect(r, ui.mx, ui.my)) {
        B.npcMenuKey = 0;                  /* tapped elsewhere */
    }
    ui_popOverlay();
}

void builder_renderMapLayer(void) {
    SDL_Rect view = {0, 0, VIEW_W, VIEW_H};
    int mouseIn = ui_inRect(view, ui.mx, ui.my) && ui_hover(view) && !builder_modalOpen()
                  && !B.tileDrop.open && !B.npcDrop.open && !B.promptOpen;
    int cx = ui.mx / TILE_SIZE, cy = ui.my / TILE_SIZE;

    if (!B.editing) {
        /* normal play: click a tile to walk there, an NPC to walk up and talk
           to it (or fight it), an item to pick it up. Right click attacks. */
        int arrowUsed = edgeArrows(mouseIn && !B.npcMenuKey);
        if (!arrowUsed && !B.npcMenuKey && mouseIn && (ui.pressed || ui.rightPressed) && cx < MAP_WIDTH && cy < MAP_HEIGHT) {
            ScreenNpc* n = npcs_atTile(worldX(cx), worldY(cy));
            int item = ground_at(worldX(cx), worldY(cy));
            int right = ui.rightPressed;
            ui_eatClick();
            ui.rightPressed = 0;
            if (n && ui_mobile && n->options[0] && n->options[1] && !right)
                B.npcMenuKey = n->key;             /* no right click on a phone: ask */
            else if (n)
                walk_toNpc(n, right || !n->options[0]);
            else if (item && !right)
                walk_toGround(item);
            else if (ui_mobile && players_tapAt(worldX(cx), worldY(cy)))
                ;                                  /* tapped a player: show their name */
            else if (!right)
                walk_to(worldX(cx), worldY(cy));
        }
        if (mouseIn && !npcs_atTile(worldX(cx), worldY(cy)) && ground_at(worldX(cx), worldY(cy))) {
            ui_outline((SDL_Rect){cx * TILE_SIZE, cy * TILE_SIZE, TILE_SIZE, TILE_SIZE}, UI_YELLOW);
            int x, y, it;
            if (ground_pos(ground_at(worldX(cx), worldY(cy)), &x, &y, &it) && items_get(it)) {
                const char* nm = items_get(it)->name;
                int w = ui_textWidth(UI_FONT_SMALL, nm);
                ui_text(UI_FONT_SMALL, cx * TILE_SIZE + 16 - w / 2 + 1, cy * TILE_SIZE - 11, 0x000000ff, nm);
                ui_text(UI_FONT_SMALL, cx * TILE_SIZE + 16 - w / 2, cy * TILE_SIZE - 12, 0xffa040ff, nm);
            }
        }
        walk_render();
        ScreenNpc* hov = mouseIn ? npcs_atTile(worldX(cx), worldY(cy)) : NULL;
        if (hov)
            ui_outline((SDL_Rect){cx * TILE_SIZE, cy * TILE_SIZE, TILE_SIZE, TILE_SIZE},
                       hov->options[1] && !hov->options[0] ? UI_RED : UI_CYAN);
        return;
    }

    /* faint grid */
    for (int x = 1; x < MAP_WIDTH; x++)
        ui_line(x * TILE_SIZE, 0, x * TILE_SIZE, VIEW_H - 1, 0xffffff1e);
    for (int y = 1; y < MAP_HEIGHT; y++)
        ui_line(0, y * TILE_SIZE, VIEW_W - 1, y * TILE_SIZE, 0xffffff1e);

    SDL_Rect cell = {cx * TILE_SIZE, cy * TILE_SIZE, TILE_SIZE, TILE_SIZE};
    ScreenNpc* hoverNpc = mouseIn ? npcs_atTile(worldX(cx), worldY(cy)) : NULL;

    if (B.mode == MODE_TILES) {
        if (!ui.down || !B.canEdit)
            B.stroke = 0;
        if (mouseIn && B.canEdit) {
            SDL_Rect area = cell;
            if (B.tool == TOOL_PAINT) {
                int lo = -(B.brush - 1) / 2;
                area = (SDL_Rect){(cx + lo) * TILE_SIZE, (cy + lo) * TILE_SIZE, B.brush * TILE_SIZE, B.brush * TILE_SIZE};
                SDL_Texture* t = tiles_texture(B.tile);
                SDL_SetTextureAlphaMod(t, 170);
                for (int dy = 0; dy < B.brush; dy++)
                    for (int dx = 0; dx < B.brush; dx++) {
                        SDL_Rect c = {area.x + dx * TILE_SIZE, area.y + dy * TILE_SIZE, TILE_SIZE, TILE_SIZE};
                        if (c.x >= 0 && c.y >= 0 && c.x < VIEW_W && c.y < VIEW_H)
                            SDL_RenderCopy(uiRenderer, t, NULL, &c);
                    }
                SDL_SetTextureAlphaMod(t, 255);
            }
            ui_outline(area, B.tool == TOOL_PICK ? UI_CYAN : UI_YELLOW);
            if (ui.pressed) {
                ui_eatClick();
                if (B.tool == TOOL_PAINT) {
                    B.stroke = 1;
                    B.lastCX = cx;
                    B.lastCY = cy;
                    setCell(cx, cy, B.tile);
                } else if (B.tool == TOOL_FILL) {
                    floodFill(cx, cy);
                } else {
                    int t = cellTile(cx, cy);
                    if (t >= 0) {
                        B.tile = t;
                        B.tool = TOOL_PAINT;
                        LibTile* lt = tiles_get(t);
                        ui_toast(1, "Picked %s.", lt ? lt->name : "that tile");
                    }
                }
            } else if (B.stroke && ui.down) {
                int nx = cx < 0 ? 0 : cx >= MAP_WIDTH ? MAP_WIDTH - 1 : cx;
                int ny = cy < 0 ? 0 : cy >= MAP_HEIGHT ? MAP_HEIGHT - 1 : cy;
                paintLine(B.lastCX, B.lastCY, nx, ny);
                B.lastCX = nx;
                B.lastCY = ny;
            }
        } else if (B.stroke && ui.down && B.canEdit) {
            /* dragged off the map: finish the line at the edge */
            int nx = ui.mx / TILE_SIZE, ny = ui.my / TILE_SIZE;
            nx = nx < 0 ? 0 : nx >= MAP_WIDTH ? MAP_WIDTH - 1 : nx;
            ny = ny < 0 ? 0 : ny >= MAP_HEIGHT ? MAP_HEIGHT - 1 : ny;
            paintLine(B.lastCX, B.lastCY, nx, ny);
            B.lastCX = nx;
            B.lastCY = ny;
        } else if (mouseIn && !B.canEdit) {
            ui_outline(cell, UI_RED);
        }
    } else {                           /* MODE_NPCS */
        B.stroke = 0;
        if (mouseIn && B.placing) {
            if (hoverNpc == NULL) {
                SDL_Texture* t = npcTypes_texture(B.npcType);
                SDL_SetTextureAlphaMod(t, 170);
                SDL_RenderCopy(uiRenderer, t, NULL, &cell);
                SDL_SetTextureAlphaMod(t, 255);
            }
            ui_outline(cell, hoverNpc ? UI_RED : UI_YELLOW);
            if (ui.pressed) {
                ui_eatClick();
                spawnAt(cx, cy);
            }
        } else if (mouseIn && hoverNpc && B.deleting) {
            ui_outline(cell, hoverNpc->canManage ? UI_RED : 0x777777ff);
            if (hoverNpc->canManage) {
                ui_line(cell.x + 4, cell.y + 4, cell.x + 27, cell.y + 27, UI_RED);
                ui_line(cell.x + 27, cell.y + 4, cell.x + 4, cell.y + 27, UI_RED);
            }
            if (ui.pressed) {
                ui_eatClick();
                if (hoverNpc->canManage)
                    net_removeNpc(hoverNpc->key);
                else
                    ui_toast(0, "Only admins (or whoever placed %s) can remove it.", hoverNpc->name);
            }
        } else if (mouseIn && hoverNpc) {
            ui_outline(cell, hoverNpc->canManage ? UI_YELLOW : UI_CYAN);
            if (ui.pressed) {
                ui_eatClick();
                if (hoverNpc->canManage) {
                    B.managerKey = hoverNpc->key;
                    B.confirmRemove = 0;
                } else {
                    ui_toast(0, "Only admins (or whoever placed %s) can change it.", hoverNpc->name);
                }
            }
        }
    }
    banner();
}

/* ---------------- popups over the map ---------------- */

static void spawnPrompt(void) {
    LibNpc* t = npcTypes_get(B.npcType);
    if (!B.promptOpen || t == NULL) {
        B.promptOpen = 0;
        return;
    }
    SDL_Rect r = {VIEW_W / 2 - 160, VIEW_H / 2 - 60, 320, 112};
    ui_pushOverlay(r);
    ui_panel(r);
    ui_textf(UI_FONT_BIG, r.x + 12, r.y + 10, UI_TEXT, "Place %s", t->name);
    ui_text(UI_FONT_NORMAL, r.x + 12, r.y + 36, UI_DIM, "Do you want to give it something to say?");
    SDL_Rect a = {r.x + 12, r.y + 68, 130, 30}, b = {r.x + 150, r.y + 68, 90, 30}, c = {r.x + 248, r.y + 68, 60, 30};
    if (ui_button(a, "Write dialogue")) {
        B.promptOpen = 0;
        dialogueEditor_openForSpawn(t->id, B.promptX, B.promptY);
    }
    if (ui_button(b, "No dialogue")) {
        B.promptOpen = 0;
        net_spawnNpc(t->id, B.promptX, B.promptY, "-");
    }
    if (ui_button(c, "Cancel") || ui.keyEscape)
        B.promptOpen = 0;
    if (ui.pressed && !ui_inRect(r, ui.mx, ui.my))
        ui_eatClick();                 /* modal: ignore clicks outside */
    ui_popOverlay();
}

static void managerPopup(void) {
    ScreenNpc* n = B.managerKey >= 0 ? npcs_get(B.managerKey) : NULL;
    if (n == NULL || !B.editing) {
        B.managerKey = -1;
        return;
    }
    int sx = TILE_SIZE * (n->x % MAP_WIDTH), sy = TILE_SIZE * (n->y % MAP_HEIGHT);
    SDL_Rect r = {sx + TILE_SIZE + 4, sy - 8, 214, 104};
    if (r.x + r.w > VIEW_W - 2) r.x = sx - r.w - 4;
    if (r.y + r.h > VIEW_H - 2) r.y = VIEW_H - 2 - r.h;
    if (r.y < 22) r.y = 22;
    ui_pushOverlay(r);
    ui_panel(r);
    ui_text(UI_FONT_NORMAL, r.x + 10, r.y + 8, UI_YELLOW, n->name);
    ui_textf(UI_FONT_SMALL, r.x + 10, r.y + 26, UI_DIM, strcmp(n->placedBy, "-") ? "placed by %s  -  %s" : "%soriginal NPC  -  %s",
             strcmp(n->placedBy, "-") ? n->placedBy : "", n->hasDialogue ? "has dialogue" : "no dialogue");
    SDL_Rect a = {r.x + 10, r.y + 44, 194, 24};
    SDL_Rect b = {r.x + 10, r.y + 72, 120, 24}, c = {r.x + 138, r.y + 72, 66, 24};
    if (ui_buttonEx(a, n->hasDialogue ? "Edit dialogue" : "Add dialogue", n->options[0], 0)) {
        if (n->hasDialogue) {
            B.awaitDialogueKey = n->key;
            net_fetchDialogue(n->key); /* the reply opens the editor */
        } else {
            dialogueEditor_openForNpc(n->key, NULL);
        }
        B.managerKey = -1;
    }
    if (ui_buttonEx(b, B.confirmRemove ? "Really remove?" : "Remove NPC", 1, B.confirmRemove)) {
        if (B.confirmRemove)
            net_removeNpc(n->key);
        else
            B.confirmRemove = 1;
    }
    if (ui_button(c, "Close") || ui.keyEscape)
        B.managerKey = -1;
    if (ui.pressed && !ui_inRect(r, ui.mx, ui.my))
        B.managerKey = -1;             /* clicked away */
    ui_popOverlay();
}

/* ---------------- control panel ---------------- */

static void tileItem(int i, UIListItem* out, void* ctx) {
    LibTile* t = tiles_at(i);
    out->label = t->name;
    out->detail = t->walkable ? NULL : "solid";
    out->icon = tiles_texture(t->id);
}

static void npcItem(int i, UIListItem* out, void* ctx) {
    static char details[8][16];
    LibNpc* n = npcTypes_at(i);
    char* d = details[i % 8];
    if (n->level > 0)
        snprintf(d, 16, "lvl %d", n->level);
    else
        d[0] = '\0';
    out->label = n->name;
    out->detail = d;
    out->icon = npcTypes_texture(n->id);
}

static void idlePanel(SDL_Rect p) {
    ui_text(UI_FONT_BIG, p.x + 10, p.y + 8, UI_YELLOW, "Builder");
    ui_textWrapped(UI_FONT_SMALL, p.x + 10, p.y + 34, p.w - 20, UI_DIM,
                   "Anyone can build on blank chunks. Draw your own tiles and NPCs and give them dialogue.");
    if (ui_button((SDL_Rect){p.x + 10, p.y + 96, p.w - 20, 30}, "Open Map Editor"))
        builder_openEditor(0);
    if (ui_button((SDL_Rect){p.x + 10, p.y + 134, p.w - 20, 30}, "Open NPC Editor"))
        builder_openEditor(1);
}

static void exitButton(SDL_Rect p, int y) {
    if (ui_buttonEx((SDL_Rect){p.x + 6, y, p.w - 12, 22}, B.confirmExit ? "Discard edits and exit?" : "Exit Editor", 1, B.confirmExit)) {
        if (B.dirty && !B.confirmExit)
            B.confirmExit = 1;
        else
            builder_setEditing(0);
    }
}

static void tilesPanel(SDL_Rect p) {
    SDL_Rect drop = {p.x + 6, p.y + 26, p.w - 12, 30};
    SDL_Rect popup = {p.x - 236, drop.y, 232, 572 - drop.y}  /* opens over the map, beside the tab */;
    int sel = tiles_indexOf(B.tile);
    int picked = ui_dropList(&B.tileDrop, drop, popup, tiles_count(), tileItem, NULL, sel, "Pick a tile...");
    if (picked >= 0) {
        B.tile = tiles_at(picked)->id;
        if (B.tool == TOOL_PICK)
            B.tool = TOOL_PAINT;
    }
    int y = p.y + 62, w = (p.w - 12 - 8) / 3;
    const char* tools[3] = {"Paint", "Fill", "Pick"};
    for (int i = 0; i < 3; i++) {
        if (ui_buttonEx((SDL_Rect){p.x + 6 + i * (w + 4), y, w, 22}, tools[i], 1, B.tool == i))
            B.tool = i;
    }
    y += 28;
    ui_text(UI_FONT_SMALL, p.x + 8, y + 4, UI_DIM, "Brush");
    for (int b = 1; b <= 3; b++) {
        char label[8];
        snprintf(label, sizeof(label), "%dx%d", b, b);
        if (ui_buttonEx((SDL_Rect){p.x + 48 + (b - 1) * 44, y, 40, 20}, label, 1, B.brush == b)) {
            B.brush = b;
            B.tool = TOOL_PAINT;
        }
    }
    y += 26;
    int half = (p.w - 12 - 4) / 2;
    if (ui_buttonEx((SDL_Rect){p.x + 6, y, half, 24}, B.saving ? "Saving..." : "Save", B.dirty && B.canEdit && !B.saving, B.dirty)) {
        B.saving = 1;
        net_saveChunk(B.section, mapData());
    }
    if (ui_buttonEx((SDL_Rect){p.x + 10 + half, y, half, 24}, "Revert", B.dirty, 0))
        revert();
    y += 30;
    if (ui_button((SDL_Rect){p.x + 6, y, half, 24}, "Create Tile"))
        pixelEditor_open(PIXEL_TILE);
    LibTile* cur = tiles_get(B.tile);
    if (ui_buttonEx((SDL_Rect){p.x + 10 + half, y, half, 24}, "Edit Tile", cur && mayEditThing(cur->creator), 0))
        pixelEditor_openEdit(PIXEL_TILE, B.tile);
    y += 30;
    exitButton(p, y);
    if (!B.canEdit)
        ui_text(UI_FONT_SMALL, p.x + 8, p.y + p.h - 15, UI_RED, "Locked - you can still create tiles.");
    else if (cur && !mayEditThing(cur->creator))
        ui_text(UI_FONT_SMALL, p.x + 8, p.y + p.h - 15, UI_DIM, "Edit Tile: admins or its maker.");
}

static void npcsPanel(SDL_Rect p) {
    ui_text(UI_FONT_SMALL, p.x + 8, p.y + 24, UI_DIM, "NPC to place:");
    SDL_Rect drop = {p.x + 6, p.y + 38, p.w - 12, 30};
    SDL_Rect popup = {p.x - 236, drop.y, 232, 572 - drop.y}  /* opens over the map, beside the tab */;
    if (B.npcType < 0 && npcTypes_count() > 0)
        B.npcType = npcTypes_at(0)->id;
    int picked = ui_dropList(&B.npcDrop, drop, popup, npcTypes_count(), npcItem, NULL, npcTypes_indexOf(B.npcType), "Pick an NPC...");
    if (picked >= 0) {
        B.npcType = npcTypes_at(picked)->id;
        B.placing = B.canEdit;             /* picking one is ready to place right away */
        B.deleting = 0;
        if (!B.canEdit)
            ui_toast(0, "You can't place NPCs in this chunk. Find a blank chunk to build on!");
    }
    int y = p.y + 74;
    if (ui_buttonEx((SDL_Rect){p.x + 6, y, p.w - 12, 26}, B.placing ? "Click the map to place it" : "Place NPC",
                    B.canEdit && B.npcType >= 0, B.placing)) {
        B.placing = !B.placing;
        B.deleting = 0;
    }
    y += 32;
    int half = (p.w - 12 - 4) / 2;
    if (ui_button((SDL_Rect){p.x + 6, y, half, 24}, "Create NPC"))
        pixelEditor_open(PIXEL_NPC);
    LibNpc* cur = npcTypes_get(B.npcType);
    if (ui_buttonEx((SDL_Rect){p.x + 10 + half, y, half, 24}, "Edit NPC", cur && mayEditThing(cur->creator), 0))
        pixelEditor_openEdit(PIXEL_NPC, B.npcType);
    y += 30;
    if (ui_buttonEx((SDL_Rect){p.x + 6, y, p.w - 12, 24}, B.deleting ? "Click an NPC to remove it" : "Remove NPCs", 1, B.deleting)) {
        B.deleting = !B.deleting;
        B.placing = 0;
    }
    y += 30;
    exitButton(p, y);
    y += 28;
    ui_textWrapped(UI_FONT_SMALL, p.x + 8, y, p.w - 16, B.canEdit ? UI_DIM : UI_RED,
                   B.canEdit ? "Click an NPC you placed to edit what it says."
                             : "Locked chunk: you can't place NPCs here, but you can still create them.");
}

/* the wrench tab: map editor controls, then your appearance */
void builder_renderSettings(SDL_Rect area) {
    ui_claim(area);
    ui_text(UI_FONT_BIG, area.x + 10, area.y + 6, 0x101010ff, "Settings");
    SDL_Rect p = {area.x + 4, area.y + 30, area.w - 8, 246};
    ui_panel(p);
    int below = p.y + p.h + 8;
    if (ui_button((SDL_Rect){area.x + 10, below, area.w - 20, 26}, "Change appearance"))
        customize_open(0);
    if (!B.editing) {
        idlePanel(p);
        return;
    }
    ui_text(UI_FONT_NORMAL, p.x + 8, p.y + 6, UI_YELLOW, B.mode == MODE_TILES ? "MAP EDITOR" : "NPC EDITOR");
    const char* pill = B.rights == RIGHTS_BLANK ? "BLANK" : B.rights == RIGHTS_YOURS ? "YOURS" : B.rights == RIGHTS_ADMIN ? "ADMIN" : "LOCKED";
    Uint32 col = B.rights == RIGHTS_LOCKED ? UI_RED : B.rights == RIGHTS_ADMIN ? UI_YELLOW : UI_GREEN;
    int pw = ui_textWidth(UI_FONT_SMALL, pill) + 10;
    SDL_Rect pr = {p.x + p.w - pw - 6, p.y + 6, pw, 15};
    ui_outline(pr, col);
    ui_textCentered(UI_FONT_SMALL, pr, col, pill);
    if (B.mode == MODE_TILES)
        tilesPanel(p);
    else
        npcsPanel(p);
}

void builder_renderOverlays(void) {
    if (B.editing) {
        spawnPrompt();
        managerPopup();
    } else if (B.npcMenuKey) {
        npcMenu();
    }
    dialogueBox_render();
    if (pixelEditor_isOpen())
        pixelEditor_render();
    if (dialogueEditor_isOpen())
        dialogueEditor_render();
    if (worldMap_isOpen())
        worldMap_render();
    if (customize_isOpen())
        customize_render();
    ui.modalOpen = builder_modalOpen();
    ui_renderToast((SDL_Rect){0, 20, VIEW_W, VIEW_H - 20});
}
