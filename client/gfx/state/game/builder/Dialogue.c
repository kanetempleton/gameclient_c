#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NPC dialogue: a guided editor, and the box that plays it in game.
 *
 * Wire format (same as the server's NpcLib.h): pages split by '|'; each
 * page is "npc text^reply~target^reply~target"; target n = next page,
 * 0 = end, 1..8 = page number. */

#define MAX_PAGES 8
#define MAX_REPLIES 3
#define TEXT_CAP 121
#define REPLY_CAP 41
#define T_NEXT -1
#define T_END 0
#define T_ACTION -100            /* T_ACTION - N: ask the server for action N */

typedef struct {
    char text[TEXT_CAP];
    char reply[MAX_REPLIES][REPLY_CAP];
    int target[MAX_REPLIES];
} Page;

typedef struct {
    Page pages[MAX_PAGES];
    int count;
} Conversation;

static void parse(char* data, Conversation* c) {
    memset(c, 0, sizeof(*c));
    char* pages[MAX_PAGES];
    int np = splitExact(data, "|", pages, MAX_PAGES);
    for (int p = 0; p < np; p++) {
        char* parts[MAX_REPLIES + 1];
        int n = splitExact(pages[p], "^", parts, MAX_REPLIES + 1);
        snprintf(c->pages[p].text, TEXT_CAP, "%s", parts[0]);
        for (int r = 1; r < n; r++) {
            char* rt[2];
            if (splitExact(parts[r], "~", rt, 2) < 2)
                continue;
            snprintf(c->pages[p].reply[r - 1], REPLY_CAP, "%s", rt[0]);
            /* "a<N>": a scripted reply the server acts on (the tutorial) */
            c->pages[p].target[r - 1] = strcmp(rt[1], "n") == 0 ? T_NEXT
                                      : rt[1][0] == 'a' ? T_ACTION - atoi(rt[1] + 1) : atoi(rt[1]);
        }
    }
    c->count = np > 0 ? np : 1;
}

static int encode(Conversation* c, char* out, int cap) {
    int len = 0;
    for (int p = 0; p < c->count; p++) {
        Page* pg = &c->pages[p];
        len += snprintf(out + len, cap - len, "%s%s", p ? "|" : "", pg->text);
        for (int r = 0; r < MAX_REPLIES; r++) {
            if (pg->reply[r][0] == '\0')
                continue;
            if (pg->target[r] == T_NEXT)
                len += snprintf(out + len, cap - len, "^%s~n", pg->reply[r]);
            else
                len += snprintf(out + len, cap - len, "^%s~%d", pg->reply[r], pg->target[r]);
        }
        if (len >= cap)
            return -1;
    }
    return len;
}

static int blankText(const char* s) {
    for (; *s; s++) {
        if (*s != ' ')
            return 0;
    }
    return 1;
}

/* ================= the editor ================= */

enum { MODE_SPAWN = 0, MODE_EDIT = 1 };

static struct {
    int open, mode;
    int npcType, x, y, key;
    char npcName[25];
    Conversation c;
    int page;
    int waiting;
    char status[160];
    int previewPage;
} D;

int dialogueEditor_isOpen(void) { return D.open; }

static void openCommon(void) {
    D.open = 1;
    D.page = 0;
    D.waiting = 0;
    D.status[0] = '\0';
    ui.focus = D.c.pages[0].text;
}

void dialogueEditor_openForSpawn(int npcType, int x, int y) {
    memset(&D, 0, sizeof(D));
    LibNpc* t = npcTypes_get(npcType);
    snprintf(D.npcName, sizeof(D.npcName), "%s", t ? t->name : "this NPC");
    D.mode = MODE_SPAWN;
    D.npcType = npcType;
    D.x = x;
    D.y = y;
    D.c.count = 1;
    openCommon();
}

void dialogueEditor_openForNpc(int key, const char* current) {
    memset(&D, 0, sizeof(D));
    ScreenNpc* n = npcs_get(key);
    snprintf(D.npcName, sizeof(D.npcName), "%s", n ? n->name : "this NPC");
    D.mode = MODE_EDIT;
    D.key = key;
    if (current && *current) {
        char copy[2400];
        snprintf(copy, sizeof(copy), "%s", current);
        parse(copy, &D.c);
    } else {
        D.c.count = 1;
    }
    openCommon();
}

static void close_(void) {
    D.open = 0;
    ui.focus = NULL;
}

static const char* targetLabel(int t) {
    static char buf[24];
    if (t == T_NEXT) return "next page";
    if (t == T_END) return "end the chat";
    snprintf(buf, sizeof(buf), "page %d", t);
    return buf;
}

static int nextTarget(int t) {
    /* cycles: next page -> end -> page 1 .. page N -> next page */
    if (t == T_NEXT) return T_END;
    if (t < D.c.count) return t + 1;
    return T_NEXT;
}

static void addPage(void) {
    if (D.c.count >= MAX_PAGES)
        return;
    memset(&D.c.pages[D.c.count], 0, sizeof(Page));
    D.page = D.c.count++;
    ui.focus = D.c.pages[D.page].text;
}

static void deletePage(void) {
    if (D.c.count <= 1) {
        memset(&D.c.pages[0], 0, sizeof(Page));
        return;
    }
    int del = D.page + 1;           /* 1-based page number */
    for (int i = D.page; i < D.c.count - 1; i++)
        D.c.pages[i] = D.c.pages[i + 1];
    D.c.count--;
    /* fix replies that pointed at or past the deleted page */
    for (int p = 0; p < D.c.count; p++) {
        for (int r = 0; r < MAX_REPLIES; r++) {
            int* t = &D.c.pages[p].target[r];
            if (*t == del) *t = T_END;
            else if (*t > del) (*t)--;
        }
    }
    if (D.page >= D.c.count)
        D.page = D.c.count - 1;
    ui.focus = NULL;
}

static int validate(void) {
    for (int p = 0; p < D.c.count; p++) {
        if (blankText(D.c.pages[p].text)) {
            D.page = p;
            snprintf(D.status, sizeof(D.status), "Page %d is empty - write what %s says, or delete the page.", p + 1, D.npcName);
            ui.focus = D.c.pages[p].text;
            return 0;
        }
        for (int r = 0; r < MAX_REPLIES; r++) {
            if (blankText(D.c.pages[p].reply[r]))
                D.c.pages[p].reply[r][0] = '\0';
            if (D.c.pages[p].target[r] > D.c.count)
                D.c.pages[p].target[r] = T_END;
        }
    }
    return 1;
}

static void save(void) {
    if (!validate())
        return;
    char data[2400];
    if (encode(&D.c, data, sizeof(data)) < 0) {
        snprintf(D.status, sizeof(D.status), "That's too much text - try shorter pages.");
        return;
    }
    if (D.mode == MODE_SPAWN)
        net_spawnNpc(D.npcType, D.x, D.y, data);
    else
        net_setDialogue(D.key, data);
    D.waiting = 1;
    snprintf(D.status, sizeof(D.status), "Saving...");
}

void dialogueEditor_onResult(int ok, const char* kind, int id, const char* msg) {
    if (!D.open || !D.waiting)
        return;
    D.waiting = 0;
    if (ok)
        close_();
    else
        snprintf(D.status, sizeof(D.status), "%s", msg);
}

static void drawBox(SDL_Rect r, int npcType, const char* name, Page* pg, int pageIndex, int pageCount, int interactive, int* chosen);

void dialogueEditor_render(void) {
    SDL_Rect win = {0, 0, 640, 576};
    ui_pushOverlay(win);
    ui_fill(win, 0x111111f4);
    ui_outline(win, UI_BORDER);
    ui_textf(UI_FONT_BIG, 16, 10, UI_YELLOW, "What does %s say?", D.npcName);

    /* the guide */
    SDL_Rect guide = {16, 38, 608, 46};
    ui_fill(guide, 0x1f2a1fff);
    ui_outline(guide, 0x3d5a3dff);
    ui_textWrapped(UI_FONT_SMALL, 24, 43, 592, 0xc8e6c8ff,
                   "1. Write what the NPC says on each page.   2. Optionally add up to 3 replies the player can click - each one "
                   "goes to another page or ends the chat.   3. Pages without replies show a Continue button. Players see it when they click the NPC.");

    /* page tabs */
    int x = 16, y = 92;
    for (int p = 0; p < D.c.count; p++) {
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "Page %d", p + 1);
        if (ui_buttonEx((SDL_Rect){x, y, 64, 24}, lbl, 1, p == D.page)) {
            D.page = p;
            ui.focus = D.c.pages[p].text;
        }
        x += 68;
    }
    if (D.c.count < MAX_PAGES && ui_button((SDL_Rect){x, y, 82, 24}, "+ Add page"))
        addPage();
    if (ui_button((SDL_Rect){624 - 100, y, 100, 24}, D.c.count > 1 ? "Delete page" : "Clear page"))
        deletePage();

    Page* pg = &D.c.pages[D.page];
    y = 126;
    ui_textf(UI_FONT_NORMAL, 16, y, UI_TEXT, "%s says:", D.npcName);
    ui_textArea((SDL_Rect){16, y + 18, 608, 58}, pg->text, TEXT_CAP, UI_FILTER_FREE,
                D.page == 0 ? "e.g. Hello traveller! Welcome to my shop." : "What does the NPC say on this page?");
    y += 86;
    ui_text(UI_FONT_NORMAL, 16, y, UI_TEXT, "Player replies (optional):");
    y += 20;
    for (int r = 0; r < MAX_REPLIES; r++) {
        int ry = y + r * 32;
        ui_textField((SDL_Rect){16, ry, 360, 26}, pg->reply[r], REPLY_CAP, UI_FILTER_FREE,
                     r == 0 ? "e.g. Who are you?" : r == 1 ? "e.g. What's for sale?" : "e.g. Goodbye!");
        int has = !blankText(pg->reply[r]);
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "goes to: %s", targetLabel(pg->target[r]));
        if (ui_buttonEx((SDL_Rect){384, ry, 170, 26}, lbl, has, 0))
            pg->target[r] = nextTarget(pg->target[r]);
        if (ui_buttonEx((SDL_Rect){562, ry, 62, 26}, "Clear", has, 0)) {
            pg->reply[r][0] = '\0';
            pg->target[r] = T_NEXT;
        }
    }
    y += 3 * 32 + 6;

    /* live preview of this page, exactly as players will see it */
    ui_text(UI_FONT_SMALL, 16, y, UI_DIM, "PREVIEW");
    drawBox((SDL_Rect){16, y + 14, 448, 150}, D.mode == MODE_SPAWN ? D.npcType : (npcs_get(D.key) ? npcs_get(D.key)->type : -1),
            D.npcName, pg, D.page, D.c.count, 0, NULL);

    if (D.status[0])
        ui_textWrapped(UI_FONT_NORMAL, 476, y + 14, 148, D.waiting ? UI_DIM : UI_RED, D.status);
    if (ui_button((SDL_Rect){476, 538, 70, 28}, "Cancel") || ui.keyEscape)
        close_();
    if (ui_buttonEx((SDL_Rect){554, 538, 70, 28}, D.waiting ? "..." : D.mode == MODE_SPAWN ? "Place" : "Save", !D.waiting, 1))
        save();
    if (D.mode == MODE_SPAWN && ui_buttonEx((SDL_Rect){476, 504, 148, 26}, "Place with no dialogue", !D.waiting, 0)) {
        net_spawnNpc(D.npcType, D.x, D.y, "-");
        D.waiting = 1;
    }
    if (D.mode == MODE_EDIT && ui_buttonEx((SDL_Rect){476, 504, 148, 26}, "Remove all dialogue", !D.waiting, 0)) {
        net_setDialogue(D.key, "-");
        D.waiting = 1;
    }
    ui_eatClick();
    ui_popOverlay();
}

/* ================= the in-game box ================= */

static struct {
    int open;
    int key, type;
    char name[25];
    Conversation c;
    int page;
} P;

int dialogueBox_isOpen(void) { return P.open; }
void dialogueBox_close(void) { P.open = 0; }

void dialogue_onReceived(int key, char* data) {
    ScreenNpc* n = npcs_get(key);
    if (builder_takeDialogueRequest(key)) {
        dialogueEditor_openForNpc(key, (n && n->hasDialogue) ? data : NULL);
        return;
    }
    memset(&P, 0, sizeof(P));
    P.open = 1;
    P.key = key;
    P.type = n ? n->type : -1;
    snprintf(P.name, sizeof(P.name), "%s", n ? n->name : "");
    parse(data, &P.c);
}

/* Draws one page in the dialogue box style. With interactive set, returns
 * the clicked reply in *chosen (-2 = continue/close, -1 = nothing). */
static void drawBox(SDL_Rect r, int npcType, const char* name, Page* pg, int pageIndex, int pageCount, int interactive, int* chosen) {
    if (chosen)
        *chosen = -1;
    ui_fill(r, 0x141414ff);
    ui_outline(r, UI_BORDER);
    SDL_Rect portrait = {r.x + 10, r.y + 10, 64, 64};
    ui_fill(portrait, 0x2a3a2aff);
    ui_outline(portrait, 0x777777ff);
    if (npcType >= 0)
        SDL_RenderCopy(uiRenderer, npcTypes_texture(npcType), NULL, &portrait);
    int tx = r.x + 86, tw = r.w - 96;
    ui_text(UI_FONT_NORMAL, tx, r.y + 8, UI_YELLOW, name);
    int th = ui_textWrapped(UI_FONT_NORMAL, tx, r.y + 26, tw, UI_TEXT, blankText(pg->text) ? "..." : pg->text);
    int y = r.y + 26 + th + 6;
    if (y < r.y + 66) y = r.y + 66;
    int any = 0;
    for (int i = 0; i < MAX_REPLIES; i++) {
        if (blankText(pg->reply[i]))
            continue;
        any = 1;
        char lbl[64];
        snprintf(lbl, sizeof(lbl), "> %s", pg->reply[i]);
        SDL_Rect b = {tx, y, tw, 20};
        if (interactive) {
            ui_claim(b);
            int h = ui_hover(b);
            if (h) ui_fill(b, 0x3d3415ff);
            ui_text(UI_FONT_NORMAL, b.x + 4, b.y + 3, h ? UI_YELLOW : UI_CYAN, lbl);
            if (ui_clicked(b) && chosen)
                *chosen = i;
        } else {
            ui_text(UI_FONT_NORMAL, b.x + 4, b.y + 3, UI_CYAN, lbl);
        }
        y += 22;
    }
    if (!any) {
        const char* lbl = pageIndex + 1 < pageCount ? "Continue" : "Close";
        SDL_Rect b = {r.x + r.w - 90, r.y + r.h - 30, 80, 22};
        if (interactive) {
            if (ui_button(b, lbl) && chosen)
                *chosen = -2;
        } else {
            ui_fill(b, UI_BUTTON);
            ui_outline(b, 0x777777ff);
            ui_textCentered(UI_FONT_NORMAL, b, UI_YELLOW, lbl);
        }
    }
    ui_textf(UI_FONT_SMALL, r.x + 10, r.y + r.h - 16, 0x777777ff, "page %d/%d", pageIndex + 1, pageCount);
}

void dialogueBox_render(void) {
    if (!P.open)
        return;
    ScreenNpc* n = npcs_get(P.key);
    if (n == NULL) {                    /* NPC removed or we left the chunk */
        P.open = 0;
        return;
    }
    SDL_Rect r = {0, CHATBOX_Y, VIEW_W, 192};
    ui_pushOverlay(r);
    int chosen;
    Page* pg = &P.c.pages[P.page];
    drawBox(r, P.type, P.name, pg, P.page, P.c.count, 1, &chosen);
    SDL_Rect x = {r.x + r.w - 22, r.y + 4, 18, 18};
    if (ui_button(x, "x") || ui.keyEscape)
        P.open = 0;
    if (chosen == -2) {
        if (P.page + 1 < P.c.count) P.page++;
        else P.open = 0;
    } else if (chosen >= 0) {
        int t = pg->target[chosen];
        if (t <= T_ACTION) {
            net_dialogueAction(P.key, T_ACTION - t);   /* the server answers with what's next */
            P.open = 0;
        } else if (t == T_NEXT) {
            if (P.page + 1 < P.c.count) P.page++;
            else P.open = 0;
        } else if (t == T_END || t > P.c.count) {
            P.open = 0;
        } else {
            P.page = t - 1;
        }
    }
    ui_popOverlay();
}
