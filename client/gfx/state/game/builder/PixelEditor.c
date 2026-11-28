#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Art.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include "SDL2/SDL_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Full-window pixel art editor used for "Create Tile" and "Create NPC",
 * and for editing an existing tile or NPC type. */

enum { PT_PENCIL = 0, PT_FILL = 1, PT_ERASER = 2, PT_PICKER = 3 };
#define UNDO_DEPTH 40
#define CANVAS_X 16
#define CANVAS_Y 44
#define CELL 10
#define SIDE_X 352
#define SIDE_W 272

static struct {
    int open;
    int kind;
    unsigned char px[ART_LEN];
    unsigned char undo[UNDO_DEPTH][ART_LEN];
    int undoCount;
    int color;
    int tool;
    int grid;
    int painting, lastX, lastY, paintColor;
    char name[25];
    int walkable;
    char slow[2];                 /* slowness 0-9 */
    char dps[3];                  /* damage per second, 0-99 */
    int swim;
    int brush;                    /* pencil/eraser size, 1-4 */
    int editId;                   /* -1: creating something new */
    char origArt[ART_LEN + 1];    /* the picture as it was, to tell if it changed */
    int haveOrig;
    char level[5];
    char wander[2];               /* NPCs: wanders within this many tiles (0 = stays put) */
    char cross[2];                /* NPCs: can walk on tiles up to this slowness */
    char maxHit[3], def[3];       /* NPCs: combat */
    char respawn[5];              /* NPCs: seconds to come back after being killed */
    char hp[7];
    int talk, attack;
    UIDropList baseDrop;
    int pendingBase;              /* waiting for art to arrive for "start from" */
    int waiting;
    char status[160];
    int statusOk;
    SDL_Texture* preview;
    int previewDirty;
} E;

int pixelEditor_isOpen(void) { return E.open; }

void pixelEditor_open(int kind) {
    int keepColor = E.color;
    SDL_Texture* prev = E.preview;
    memset(&E, 0, sizeof(E));
    E.preview = prev;
    E.open = 1;
    E.kind = kind;
    E.color = keepColor > 0 ? keepColor : 1;
    E.grid = 1;
    E.walkable = 1;
    E.talk = 1;
    E.pendingBase = -1;
    strcpy(E.level, "1");
    strcpy(E.hp, "10");
    strcpy(E.slow, "0");
    strcpy(E.wander, "0");
    strcpy(E.cross, "0");
    strcpy(E.maxHit, "0");
    strcpy(E.def, "0");
    strcpy(E.respawn, "60");
    strcpy(E.dps, "0");
    E.brush = 1;
    E.editId = -1;
    E.previewDirty = 1;
    ui.focus = E.name;
}

static int loadBase(int i);

/* Opens an existing tile or NPC type for editing (admins, or whoever made it) */
void pixelEditor_openEdit(int kind, int id) {
    pixelEditor_open(kind);
    E.editId = id;
    if (kind == PIXEL_TILE) {
        LibTile* t = tiles_get(id);
        if (t == NULL) {
            E.open = 0;
            return;
        }
        snprintf(E.name, sizeof(E.name), "%s", t->name);
        E.walkable = t->walkable;
        snprintf(E.slow, sizeof(E.slow), "%d", t->slow);
        snprintf(E.dps, sizeof(E.dps), "%d", t->dps);
        E.swim = t->swim;
        E.pendingBase = tiles_indexOf(id);
        tiles_texture(id);                     /* fetches the art if we don't have it */
    } else {
        LibNpc* n = npcTypes_get(id);
        if (n == NULL) {
            E.open = 0;
            return;
        }
        snprintf(E.name, sizeof(E.name), "%s", n->name);
        snprintf(E.level, sizeof(E.level), "%d", n->level);
        snprintf(E.hp, sizeof(E.hp), "%d", n->hp);
        E.talk = n->options[0];
        E.attack = n->options[1];
        snprintf(E.wander, sizeof(E.wander), "%d", n->wander);
        snprintf(E.cross, sizeof(E.cross), "%d", n->cross);
        snprintf(E.maxHit, sizeof(E.maxHit), "%d", n->maxHit);
        snprintf(E.def, sizeof(E.def), "%d", n->def);
        snprintf(E.respawn, sizeof(E.respawn), "%d", n->respawn);
        E.pendingBase = npcTypes_indexOf(id) + 1;
        npcTypes_texture(id);
    }
    snprintf(E.status, sizeof(E.status), "Loading the picture...");
    ui.focus = NULL;
}

static void close_(void) {
    E.open = 0;
    if (ui.focus == E.name || ui.focus == E.level || ui.focus == E.hp || ui.focus == E.slow || ui.focus == E.dps)
        ui.focus = NULL;
}

static void pushUndo(void) {
    if (E.undoCount == UNDO_DEPTH) {
        memmove(E.undo[0], E.undo[1], (UNDO_DEPTH - 1) * ART_LEN);
        E.undoCount--;
    }
    memcpy(E.undo[E.undoCount++], E.px, ART_LEN);
}

static void popUndo(void) {
    if (E.undoCount > 0) {
        memcpy(E.px, E.undo[--E.undoCount], ART_LEN);
        E.previewDirty = 1;
    }
}

static void toArt(char* out) {
    for (int i = 0; i < ART_LEN; i++)
        out[i] = art_char(E.px[i]);
    out[ART_LEN] = '\0';
}

static void fromArt(const char* art) {
    pushUndo();
    for (int i = 0; i < ART_LEN; i++) {
        int c = art_index(art[i]);
        E.px[i] = c < 0 ? 0 : c;
    }
    E.previewDirty = 1;
}

static void setPx(int x, int y, int c) {
    if (x < 0 || y < 0 || x >= ART_SIZE || y >= ART_SIZE)
        return;
    if (E.px[y * ART_SIZE + x] != c) {
        E.px[y * ART_SIZE + x] = c;
        E.previewDirty = 1;
    }
}

/* a square of the brush size around (x, y) */
static void stamp(int x, int y, int c) {
    int lo = -(E.brush - 1) / 2, hi = E.brush / 2;
    for (int dy = lo; dy <= hi; dy++)
        for (int dx = lo; dx <= hi; dx++)
            setPx(x + dx, y + dy, c);
}

static void line(int x0, int y0, int x1, int y1, int c) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    while (1) {
        stamp(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void fill(int x, int y, int c) {
    int from = E.px[y * ART_SIZE + x];
    if (from == c)
        return;
    static short stack[ART_LEN * 4][2];
    int sp = 0;
    stack[sp][0] = x; stack[sp][1] = y; sp++;
    while (sp > 0) {
        sp--;
        int px = stack[sp][0], py = stack[sp][1];
        if (px < 0 || py < 0 || px >= ART_SIZE || py >= ART_SIZE || E.px[py * ART_SIZE + px] != from)
            continue;
        E.px[py * ART_SIZE + px] = c;
        if (sp < ART_LEN * 4 - 4) {
            stack[sp][0] = px + 1; stack[sp][1] = py; sp++;
            stack[sp][0] = px - 1; stack[sp][1] = py; sp++;
            stack[sp][0] = px; stack[sp][1] = py + 1; sp++;
            stack[sp][0] = px; stack[sp][1] = py - 1; sp++;
        }
    }
    E.previewDirty = 1;
}

static int isBlank(void) {
    for (int i = 0; i < ART_LEN; i++) {
        if (E.px[i])
            return 0;
    }
    return 1;
}

static void checker(SDL_Rect r, int size) {
    for (int y = 0; y < r.h; y += size) {
        for (int x = 0; x < r.w; x += size) {
            SDL_Rect c = {r.x + x, r.y + y, size, size};
            if (c.x + c.w > r.x + r.w) c.w = r.x + r.w - c.x;
            if (c.y + c.h > r.y + r.h) c.h = r.y + r.h - c.y;
            ui_fill(c, ((x / size + y / size) % 2) ? 0x3a3a3aff : 0x2c2c2cff);
        }
    }
}

/* ---- "start from" list: existing tiles/NPCs to copy ---- */

static void baseItem(int i, UIListItem* out, void* ctx) {
    if (E.kind == PIXEL_TILE) {
        LibTile* t = tiles_at(i);
        out->label = t->name;
        out->icon = tiles_texture(t->id);
    } else if (i == 0) {
        out->label = "The player";
        out->icon = yourPlayer->plrImage;
    } else {
        LibNpc* n = npcTypes_at(i - 1);
        out->label = n->name;
        out->icon = npcTypes_texture(n->id);
    }
}

static int baseCount(void) {
    return E.kind == PIXEL_TILE ? tiles_count() : npcTypes_count() + 1;
}

/* Copies an existing picture into the canvas. Returns 0 if its art hasn't
 * arrived from the server yet. */
static int loadBase(int i) {
    const char* art = NULL;
    char path[64] = "";
    if (E.kind == PIXEL_TILE) {
        LibTile* t = tiles_at(i);
        if (t->custom)
            art = tiles_art(t->id);
        else
            snprintf(path, sizeof(path), "data/assets/map/%d.png", t->id);
        if (t->custom && art == NULL)
            return 0;
    } else if (i == 0) {
        snprintf(path, sizeof(path), "data/assets/entity/player.png");
    } else {
        LibNpc* n = npcTypes_at(i - 1);
        if (n->hasArt) {
            art = npcTypes_art(n->id);
            if (art == NULL)
                return 0;
        } else {
            snprintf(path, sizeof(path), "data/assets/entity/npc/%d.png", n->id);
        }
    }
    if (art) {
        fromArt(art);
        return 1;
    }
    SDL_Surface* s = IMG_Load(path);
    if (s == NULL) {
        snprintf(E.status, sizeof(E.status), "Couldn't load that picture.");
        return 1;
    }
    char conv[ART_LEN + 1];
    art_fromSurface(s, conv);
    SDL_FreeSurface(s);
    fromArt(conv);
    return 1;
}

/* ---- drawing ---- */

static void canvas(void) {
    SDL_Rect area = {CANVAS_X, CANVAS_Y, ART_SIZE * CELL, ART_SIZE * CELL};
    ui_claim(area);
    checker(area, CELL);
    for (int i = 0; i < ART_LEN; i++) {
        if (!E.px[i])
            continue;
        SDL_Rect c = {area.x + (i % ART_SIZE) * CELL, area.y + (i / ART_SIZE) * CELL, CELL, CELL};
        ui_fill(c, (artPalette[E.px[i]] << 8) | 0xff);
    }
    if (E.grid) {
        for (int k = 1; k < ART_SIZE; k++) {
            Uint32 col = k % 8 == 0 ? 0xffffff50 : 0xffffff16;
            ui_line(area.x + k * CELL, area.y, area.x + k * CELL, area.y + area.h - 1, col);
            ui_line(area.x, area.y + k * CELL, area.x + area.w - 1, area.y + k * CELL, col);
        }
    }
    ui_outline((SDL_Rect){area.x - 1, area.y - 1, area.w + 2, area.h + 2}, UI_BORDER);

    int hx = (ui.mx - area.x) / CELL, hy = (ui.my - area.y) / CELL;
    int over = ui_hover(area) && ui.mx >= area.x && ui.my >= area.y;
    if (over) {
        int b = (E.tool == PT_PENCIL || E.tool == PT_ERASER) ? E.brush : 1;
        int lo = -(b - 1) / 2;
        ui_outline((SDL_Rect){area.x + (hx + lo) * CELL, area.y + (hy + lo) * CELL, CELL * b, CELL * b}, UI_YELLOW);
    }

    if (!ui.down && !ui.rightDown)
        E.painting = 0;
    if (over && (ui.pressed || ui.rightPressed)) {
        int erase = ui.rightPressed || E.tool == PT_ERASER;
        ui_eatClick();
        if (E.tool == PT_PICKER && !ui.rightPressed) {
            E.color = E.px[hy * ART_SIZE + hx];
            if (E.color == 0) E.color = 1;
            E.tool = PT_PENCIL;
        } else if (E.tool == PT_FILL && !ui.rightPressed) {
            pushUndo();
            fill(hx, hy, E.color);
        } else {
            pushUndo();
            E.painting = 1;
            E.paintColor = erase ? 0 : E.color;
            E.lastX = hx;
            E.lastY = hy;
            stamp(hx, hy, E.paintColor);
        }
    } else if (E.painting && (ui.down || ui.rightDown)) {
        int nx = hx < 0 ? 0 : hx >= ART_SIZE ? ART_SIZE - 1 : hx;
        int ny = hy < 0 ? 0 : hy >= ART_SIZE ? ART_SIZE - 1 : hy;
        line(E.lastX, E.lastY, nx, ny, E.paintColor);
        E.lastX = nx;
        E.lastY = ny;
    }
}

static void palette(int y) {
    ui_text(UI_FONT_SMALL, SIDE_X, y, UI_DIM, "COLOURS  (right click erases)");
    y += 16;
    int s = 17;
    for (int i = 0; i < ART_COLORS; i++) {
        SDL_Rect r = {SIDE_X + (i % 16) * s, y + (i / 16) * s, s - 1, s - 1};
        ui_claim(r);
        if (i == 0) {
            checker(r, 4);
            ui_line(r.x, r.y + r.h - 1, r.x + r.w - 1, r.y, UI_RED);
        } else {
            ui_fill(r, (artPalette[i] << 8) | 0xff);
        }
        if (i == E.color) {
            ui_outline((SDL_Rect){r.x - 1, r.y - 1, r.w + 2, r.h + 2}, UI_YELLOW);
            ui_outline((SDL_Rect){r.x, r.y, r.w, r.h}, 0x000000ff);
        }
        if (ui_clicked(r)) {
            if (i == 0) {
                E.tool = PT_ERASER;
            } else {
                E.color = i;
                if (E.tool == PT_ERASER || E.tool == PT_PICKER)
                    E.tool = PT_PENCIL;
            }
        }
    }
}

static void previews(int y) {
    if (E.previewDirty || E.preview == NULL) {
        char art[ART_LEN + 1];
        toArt(art);
        if (E.preview)
            SDL_DestroyTexture(E.preview);
        E.preview = art_texture(uiRenderer, art);
        E.previewDirty = 0;
    }
    ui_text(UI_FONT_SMALL, SIDE_X, y, UI_DIM, E.kind == PIXEL_TILE ? "PREVIEW  (tiled, as it looks on the map)" : "PREVIEW  (on grass, as it looks in game)");
    y += 16;
    if (E.kind == PIXEL_TILE) {
        for (int i = 0; i < 9; i++) {
            SDL_Rect r = {SIDE_X + (i % 3) * 32, y + (i / 3) * 32, 32, 32};
            checker(r, 8);
            SDL_RenderCopy(uiRenderer, E.preview, NULL, &r);
        }
        SDL_Rect big = {SIDE_X + 112, y, 96, 96};
        checker(big, 12);
        SDL_RenderCopy(uiRenderer, E.preview, NULL, &big);
        ui_text(UI_FONT_SMALL, SIDE_X + 216, y + 40, 0x777777ff, "3x zoom");
    } else {
        SDL_Texture* grass = tiles_texture(10);
        for (int i = 0; i < 9; i++) {
            SDL_Rect r = {SIDE_X + (i % 3) * 32, y + (i / 3) * 32, 32, 32};
            SDL_RenderCopy(uiRenderer, grass, NULL, &r);
        }
        SDL_Rect mid = {SIDE_X + 32, y + 32, 32, 32};
        SDL_RenderCopy(uiRenderer, E.preview, NULL, &mid);
        SDL_Rect big = {SIDE_X + 112, y, 96, 96};
        SDL_RenderCopy(uiRenderer, grass, NULL, &big);
        SDL_RenderCopy(uiRenderer, E.preview, NULL, &big);
        if (E.name[0]) {
            char label[48];
            if (atoi(E.level) == 0 && E.level[0])
                snprintf(label, sizeof(label), "%s", E.name);
            else
                snprintf(label, sizeof(label), "%s (lvl %s)", E.name, E.level[0] ? E.level : "1");
            int w = ui_textWidth(UI_FONT_SMALL, label);
            ui_text(UI_FONT_SMALL, SIDE_X + 48 - w / 2 + 1, y + 20, 0x000000ff, label);
            ui_text(UI_FONT_SMALL, SIDE_X + 48 - w / 2, y + 19, UI_CYAN, label);
        }
    }
}

static void submit(void) {
    char art[ART_LEN + 1];
    toArt(art);
    E.statusOk = 0;
    size_t len = strlen(E.name);
    while (len > 0 && E.name[len - 1] == ' ')
        E.name[--len] = '\0';
    char* name = E.name;
    while (*name == ' ')
        name++;
    if (*name == '\0') {
        snprintf(E.status, sizeof(E.status), "Give it a name first.");
        ui.focus = E.name;
        return;
    }
    if (isBlank()) {
        snprintf(E.status, sizeof(E.status), "The canvas is empty - draw something first.");
        return;
    }
    if (E.editId >= 0 && !E.haveOrig) {
        snprintf(E.status, sizeof(E.status), "Wait for the picture to load.");
        return;
    }
    /* editing: only send the picture if it changed (keeps built-in tiles' PNGs) */
    const char* sendArt = E.editId >= 0 && strcmp(art, E.origArt) == 0 ? NULL : art;
    if (E.kind == PIXEL_TILE) {
        int slow = atoi(E.slow), dps = atoi(E.dps);
        if (slow > 9) {
            snprintf(E.status, sizeof(E.status), "Slowness can be 0-9.");
            return;
        }
        if (E.editId >= 0)
            net_editTile(E.editId, E.walkable, slow, dps, E.swim, name, sendArt);
        else
            net_createTile(E.walkable, slow, dps, E.swim, name, art);
    } else {
        int lvl = atoi(E.level), hp = atoi(E.hp);
        if (lvl < 0 || lvl > 999 || hp < 1 || hp > 100000) {
            snprintf(E.status, sizeof(E.status), "Level must be 0-999 and hitpoints 1-100000.");
            return;
        }
        int wander = atoi(E.wander), cross = atoi(E.cross);
        if (wander > 6) {
            snprintf(E.status, sizeof(E.status), "Wandering can be 0-6 tiles.");
            return;
        }
        int respawn = atoi(E.respawn);
        if (respawn < 1) {
            snprintf(E.status, sizeof(E.status), "Respawn time must be at least 1 second.");
            return;
        }
        char move[48];
        snprintf(move, sizeof(move), "%d,%d,%d,%d,%d", wander, cross, atoi(E.maxHit), atoi(E.def), respawn);
        if (E.editId >= 0)
            net_editNpc(E.editId, lvl, hp, E.talk, E.attack, name, sendArt, move);
        else
            net_createNpc(lvl, hp, E.talk, E.attack, name, art, move);
    }
    E.waiting = 1;
    snprintf(E.status, sizeof(E.status), "Sending to the server...");
}

void pixelEditor_onResult(int ok, const char* kind, int id, const char* msg) {
    if (!E.open || !E.waiting)
        return;
    E.waiting = 0;
    if (ok) {
        if (E.editId < 0 && E.kind == PIXEL_TILE)
            builder_selectTile(id);
        else if (E.editId < 0)
            builder_selectNpcType(id);
        close_();
        ui_toast(1, "%s", msg);
    } else {
        E.statusOk = 0;
        snprintf(E.status, sizeof(E.status), "%s", msg);
    }
}

void pixelEditor_render(void) {
    SDL_Rect win = {0, 0, 640, 576};
    ui_pushOverlay(win);
    ui_fill(win, 0x111111f4);
    ui_outline(win, UI_BORDER);
    const char* heading = E.editId >= 0 ? (E.kind == PIXEL_TILE ? "Edit Tile" : "Edit NPC")
                                        : (E.kind == PIXEL_TILE ? "Create a Tile" : "Create an NPC");
    ui_text(UI_FONT_BIG, 16, 10, UI_YELLOW, heading);
    ui_text(UI_FONT_SMALL, 16 + ui_textWidth(UI_FONT_BIG, heading) + 12, 16, UI_DIM,
            "32 x 32 pixels. Left click draws, right click erases. Ctrl+Z undoes.");

    canvas();

    /* right column */
    int y = 44;
    palette(y);
    y += 16 + 4 * 17 + 8;
    const char* tools[4] = {"Pencil", "Fill", "Eraser", "Picker"};
    int bw = (SIDE_W - 12) / 4;
    for (int i = 0; i < 4; i++) {
        if (ui_buttonEx((SDL_Rect){SIDE_X + i * (bw + 4), y, bw, 24}, tools[i], 1, E.tool == i))
            E.tool = i;
    }
    y += 30;
    if (ui_buttonEx((SDL_Rect){SIDE_X, y, bw, 24}, "Undo", E.undoCount > 0, 0) || ui.keyUndo)
        popUndo();
    if (ui_button((SDL_Rect){SIDE_X + (bw + 4), y, bw, 24}, "Clear")) {
        pushUndo();
        memset(E.px, 0, sizeof(E.px));
        E.previewDirty = 1;
    }
    if (ui_button((SDL_Rect){SIDE_X + 2 * (bw + 4), y, bw, 24}, "Flip")) {
        pushUndo();
        for (int r = 0; r < ART_SIZE; r++) {
            for (int c = 0; c < ART_SIZE / 2; c++) {
                unsigned char t = E.px[r * ART_SIZE + c];
                E.px[r * ART_SIZE + c] = E.px[r * ART_SIZE + ART_SIZE - 1 - c];
                E.px[r * ART_SIZE + ART_SIZE - 1 - c] = t;
            }
        }
        E.previewDirty = 1;
    }
    if (ui_buttonEx((SDL_Rect){SIDE_X + 3 * (bw + 4), y, bw, 24}, "Grid", 1, E.grid))
        E.grid = !E.grid;
    y += 30;
    ui_text(UI_FONT_SMALL, SIDE_X, y + 6, UI_DIM, "BRUSH SIZE");
    for (int b = 1; b <= 4; b++) {
        char label[4];
        snprintf(label, sizeof(label), "%d", b);
        if (ui_buttonEx((SDL_Rect){SIDE_X + 80 + (b - 1) * 48, y, 44, 22}, label, 1, E.brush == b))
            E.brush = b;
    }
    y += 32;

    previews(y);
    y += 16 + 96 + 12;

    /* "start from" goes last in the column so its list can open downwards
       without covering anything that matters */
    ui_text(UI_FONT_SMALL, SIDE_X, y, UI_DIM, E.kind == PIXEL_TILE ? "START FROM AN EXISTING TILE" : "START FROM AN EXISTING CHARACTER");
    y += 15;
    SDL_Rect drop = {SIDE_X, y, SIDE_W, 28};
    SDL_Rect popup = {SIDE_X, 44, SIDE_W, y - 48};
    int picked = ui_dropList(&E.baseDrop, drop, popup, baseCount(), baseItem, NULL, -1, "Copy an existing picture...");
    if (picked >= 0 && !loadBase(picked)) {
        E.pendingBase = picked;
        snprintf(E.status, sizeof(E.status), "Loading that picture...");
    }
    if (E.pendingBase >= 0 && loadBase(E.pendingBase)) {
        E.pendingBase = -1;
        E.status[0] = '\0';
        if (E.editId >= 0 && !E.haveOrig) {  /* the picture being edited has arrived */
            toArt(E.origArt);
            E.haveOrig = 1;
            E.undoCount = 0;
        }
    }

    /* fields under the canvas */
    int fy = CANVAS_Y + ART_SIZE * CELL + 14;
    ui_text(UI_FONT_NORMAL, CANVAS_X, fy + 6, UI_TEXT, "Name");
    if (ui_textField((SDL_Rect){CANVAS_X + 70, fy, 250, 26}, E.name, E.kind == PIXEL_TILE ? 21 : 25, UI_FILTER_NAME,
                     E.kind == PIXEL_TILE ? "e.g. Lava, Wood Floor" : "e.g. Old Fisherman"))
        submit();
    fy += 34;
    if (E.kind == PIXEL_TILE) {
        ui_checkbox((SDL_Rect){CANVAS_X, fy, 300, 22}, "Players can walk on it", &E.walkable);
        fy += 28;
        if (E.walkable) {
            ui_text(UI_FONT_NORMAL, CANVAS_X, fy + 5, UI_TEXT, "Slowness");
            ui_textField((SDL_Rect){CANVAS_X + 78, fy, 34, 24}, E.slow, sizeof(E.slow), UI_FILTER_DIGITS, "0");
            ui_text(UI_FONT_SMALL, CANVAS_X + 116, fy + 7, UI_DIM, "0-9");
            ui_text(UI_FONT_NORMAL, CANVAS_X + 160, fy + 5, UI_TEXT, "Damage/sec");
            ui_textField((SDL_Rect){CANVAS_X + 252, fy, 40, 24}, E.dps, sizeof(E.dps), UI_FILTER_DIGITS, "0");
            fy += 30;
            ui_checkbox((SDL_Rect){CANVAS_X, fy, 320, 22}, "Swimming (uses up Cardio, then drowns)", &E.swim);
            fy += 26;
            ui_textWrapped(UI_FONT_SMALL, CANVAS_X, fy, 320, UI_DIM,
                           "Slowness 1 = half speed, 2 = a third... e.g. Water: slowness 1 + swimming. Lava: 5 damage/sec.");
        } else {
            ui_textWrapped(UI_FONT_SMALL, CANVAS_X, fy, 320, UI_DIM, "Solid: blocks players, like walls.");
        }
    } else {
        ui_text(UI_FONT_NORMAL, CANVAS_X, fy + 5, UI_TEXT, "Level");
        ui_textField((SDL_Rect){CANVAS_X + 70, fy, 60, 24}, E.level, 4, UI_FILTER_DIGITS, "1");
        ui_text(UI_FONT_NORMAL, CANVAS_X + 150, fy + 5, UI_TEXT, "Hitpoints");
        ui_textField((SDL_Rect){CANVAS_X + 220, fy, 100, 24}, E.hp, 7, UI_FILTER_DIGITS, "10");
        fy += 30;
        ui_checkbox((SDL_Rect){CANVAS_X, fy, 150, 22}, "Can talk", &E.talk);
        ui_checkbox((SDL_Rect){CANVAS_X + 150, fy, 170, 22}, "Can be attacked", &E.attack);
        fy += 28;
        ui_text(UI_FONT_NORMAL, CANVAS_X, fy + 5, UI_TEXT, "Wanders");
        ui_textField((SDL_Rect){CANVAS_X + 70, fy, 34, 24}, E.wander, sizeof(E.wander), UI_FILTER_DIGITS, "0");
        ui_text(UI_FONT_SMALL, CANVAS_X + 108, fy + 7, UI_DIM, "tiles");
        ui_text(UI_FONT_NORMAL, CANVAS_X + 150, fy + 5, UI_TEXT, "Walks through");
        ui_textField((SDL_Rect){CANVAS_X + 252, fy, 34, 24}, E.cross, sizeof(E.cross), UI_FILTER_DIGITS, "0");
        fy += 28;
        ui_text(UI_FONT_NORMAL, CANVAS_X, fy + 5, UI_TEXT, "Max hit");
        ui_textField((SDL_Rect){CANVAS_X + 60, fy, 34, 24}, E.maxHit, sizeof(E.maxHit), UI_FILTER_DIGITS, "0");
        ui_text(UI_FONT_NORMAL, CANVAS_X + 104, fy + 5, UI_TEXT, "DEF");
        ui_textField((SDL_Rect){CANVAS_X + 138, fy, 34, 24}, E.def, sizeof(E.def), UI_FILTER_DIGITS, "0");
        ui_text(UI_FONT_NORMAL, CANVAS_X + 182, fy + 5, UI_TEXT, "Respawn");
        ui_textField((SDL_Rect){CANVAS_X + 248, fy, 44, 24}, E.respawn, sizeof(E.respawn), UI_FILTER_DIGITS, "60");
        ui_text(UI_FONT_SMALL, CANVAS_X + 296, fy + 7, UI_DIM, "s");
        fy += 28;
        ui_textWrapped(UI_FONT_SMALL, CANVAS_X, fy, 324, UI_DIM,
                       "Wanders 0 = stays put. Walks through: slowest tiles it can cross (1 = water). Level 0 hides its level.");
    }

    /* footer */
    if (E.status[0])
        ui_textWrapped(UI_FONT_NORMAL, SIDE_X, 506, SIDE_W, E.waiting ? UI_DIM : UI_RED, E.status);
    if (ui_button((SDL_Rect){SIDE_X, 538, 100, 28}, "Cancel") || ui.keyEscape)
        close_();
    if (ui_buttonEx((SDL_Rect){SIDE_X + SIDE_W - 160, 538, 160, 28},
                    E.waiting ? "Saving..." : E.editId >= 0 ? "Save Changes" : E.kind == PIXEL_TILE ? "Create Tile" : "Create NPC",
                    !E.waiting, 1))
        submit();
    ui_eatClick();                     /* nothing behind the editor gets clicks */
    ui_popOverlay();
}
