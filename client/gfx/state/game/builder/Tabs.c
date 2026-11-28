#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../ui/Items.h"
#include "../hud/HUD.h"
#include "../../../../net/communication/BuilderNet.h"
#include "../../../../net/communication/SendMessage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The twelve HUD tabs (top right). Each draws into the menu area below
 * the icons: MENU_X, MENU_Y, MENU_W x MENU_H. */

#define GAME_VERSION "2.0.1"
#define GAME_UPDATED "Nov 28, 2026"
#define GAME_UPDATE_NOTES \
    "World builder update. Anyone can build on blank parts of the map, draw new tiles and NPCs in a pixel art " \
    "editor, and write what NPCs say. New interface: character creator, minimap, world map, private messages, " \
    "inventory, equipment, stats, quests and chat above your head."

/* dark text on the grey menu background */
#define T_TEXT 0x101010ff
#define T_DIM  0x383838ff
#define T_RED  0xc00000ff
#define T_BOX  0x8c8c8cff
#define T_EDGE 0x555555ff

#define INV_SLOTS 40
#define MAX_CONVOS 100
#define MAX_MSGS 200

typedef struct {
    long when;
    int mine;
    char text[124];
} Msg;

static struct {
    int attackStyle;                       /* 0 punch, 1 kick (looks only, for now) */
    int inv[INV_SLOTS][2];
    int level, hp, maxHp, power, maxPower, cardio, maxCardio;
    char account[13];
    long created;
    int questView;
    /* messages */
    int msgView;                           /* 0 list, 1 who to message, 2 conversation */
    struct { char name[13]; int unread; } convos[MAX_CONVOS];
    int nConvos, listScroll;
    char prompt[13];
    int checking;
    Uint32 checkingAt;
    char promptErr[64];
    char other[13];
    Msg msgs[MAX_MSGS];
    int nMsgs, msgScroll, loadingConvo;
    char draft[121];
    char convoErr[80];
    /* information */
    int pwForm, pwWaiting, pwOk;
    char pwOld[21], pwNew[21], pwNew2[21], pwStatus[96];
} T;

static SDL_Rect area(void) {
    SDL_Rect r = {MENU_X, MENU_Y, MENU_W, MENU_H};
    return r;
}

void tabs_reset(void) {
    memset(&T, 0, sizeof(T));
    T.level = 1;
    T.hp = T.maxHp = 10;
    T.power = T.maxPower = 1;
    T.cardio = T.maxCardio = 10;
}

static void title(SDL_Rect r, const char* text) {
    ui_text(UI_FONT_BIG, r.x + 10, r.y + 6, T_TEXT, text);
}

static void box(SDL_Rect b) {
    ui_fill(b, T_BOX);
    ui_outline(b, T_EDGE);
    ui_outline((SDL_Rect){b.x + 1, b.y + 1, b.w - 2, b.h - 2}, T_EDGE);
}

static void tooltip(const char* text) {
    int w = ui_textWidth(UI_FONT_SMALL, text) + 10;
    SDL_Rect t = {ui.mx - w / 2, ui.my - 24, w, 17};
    if (t.x + t.w > 638) t.x = 638 - t.w;
    if (t.x < MENU_X) t.x = MENU_X;
    ui_fill(t, 0xfff3a0ff);
    ui_outline(t, 0x000000ff);
    ui_text(UI_FONT_SMALL, t.x + 5, t.y + 2, 0x000000ff, text);
}

/* ---------------- combat ---------------- */

static void combatTab(SDL_Rect r) {
    title(r, "Combat Options");
    ui_text(UI_FONT_SMALL, r.x + 10, r.y + 32, T_DIM, "Attack style:");
    const char* styles[2] = {"Punch", "Kick"};
    for (int i = 0; i < 2; i++) {
        SDL_Rect b = {r.x + 10, r.y + 50 + i * 56, r.w - 20, 46};
        if (ui_buttonEx(b, styles[i], 1, T.attackStyle == i))
            T.attackStyle = i;
    }
    ui_textWrapped(UI_FONT_SMALL, r.x + 10, r.y + 170, r.w - 20, T_DIM,
                   ui_mobile ? "To fight, tap a creature (if it can also talk, pick Attack). You'll walk up and keep "
                               "hitting it until one of you wins. Walk away to stop."
                             : "To fight, click a creature that can't talk, or right click any creature you can attack. "
                               "Stand next to it and you'll keep hitting it until one of you wins. Walk away to stop.");
}

/* ---------------- inventory ---------------- */

static const char* itemName(int id) {
    const ItemInfo* it = items_get(id);
    return it ? it->name : "Unknown item";
}

/* 568 slot,item,amount|... */
void tabs_onInventory(char* data) {
    memset(T.inv, 0, sizeof(T.inv));
    if (strcmp(data, "-") == 0)
        return;
    char* save = NULL;
    for (char* e = strtok_r(data, "|", &save); e; e = strtok_r(NULL, "|", &save)) {
        int slot, item, amount;
        if (sscanf(e, "%d,%d,%d", &slot, &item, &amount) == 3 && slot >= 0 && slot < INV_SLOTS) {
            T.inv[slot][0] = item;
            T.inv[slot][1] = amount;
        }
    }
}

static void amountText(int x, int y, int amount) {
    char a[16];
    if (amount >= 10000000) snprintf(a, sizeof(a), "%dM", amount / 1000000);
    else if (amount >= 100000) snprintf(a, sizeof(a), "%dK", amount / 1000);
    else snprintf(a, sizeof(a), "%d", amount);
    ui_text(UI_FONT_SMALL, x + 1, y + 1, 0x000000ff, a);
    ui_text(UI_FONT_SMALL, x, y, 0xffff00ff, a);
}

static void inventoryTab(SDL_Rect r) {
    title(r, "Inventory");
    int s = 34, gap = 2;
    int ox = r.x + (r.w - (5 * s + 4 * gap)) / 2, oy = r.y + 30;
    int hover = -1;
    for (int i = 0; i < INV_SLOTS; i++) {
        SDL_Rect c = {ox + (i % 5) * (s + gap), oy + (i / 5) * (s + gap), s, s};
        ui_fill(c, 0x929292ff);
        ui_outline(c, 0x7a7a7aff);
        if (T.inv[i][0] > 0 && T.inv[i][1] > 0) {
            SDL_Rect ic = {c.x + 1, c.y + 1, 32, 32};
            SDL_RenderCopy(uiRenderer, items_icon(T.inv[i][0]), NULL, &ic);
            const ItemInfo* it = items_get(T.inv[i][0]);
            if (T.inv[i][1] > 1 || T.inv[i][0] == 1)     /* stacks (money) show how many */
                amountText(c.x + 2, c.y + 1, T.inv[i][1]);
            if (ui_hover(c))
                hover = i;
            if (ui_clicked(c)) {
                if (it && it->slot >= 0)
                    net_equip(i);                        /* wear / wield it */
                else
                    ui_toast(1, "%s", it ? it->examine : "Nothing interesting happens.");
            }
        }
    }
    if (hover >= 0) {
        const ItemInfo* it = items_get(T.inv[hover][0]);
        char tip[64];
        if (it && it->slot >= 0)
            snprintf(tip, sizeof(tip), "%s %s", it->slot == SLOT_WEAPON ? "Wield" : "Wear", it->name);
        else if (T.inv[hover][1] > 1 || T.inv[hover][0] == 1)
            snprintf(tip, sizeof(tip), "%s (%d)", itemName(T.inv[hover][0]), T.inv[hover][1]);
        else
            snprintf(tip, sizeof(tip), "%s", itemName(T.inv[hover][0]));
        tooltip(tip);
    }
}

/* ---------------- equipment ---------------- */

static int worn[EQUIP_SLOTS];

/* 577 slot,item|... */
void tabs_onEquipment(char* data) {
    memset(worn, 0, sizeof(worn));
    if (strcmp(data, "-") != 0) {
        char* save = NULL;
        for (char* e = strtok_r(data, "|", &save); e; e = strtok_r(NULL, "|", &save)) {
            int slot, item;
            if (sscanf(e, "%d,%d", &slot, &item) == 2 && slot >= 0 && slot < EQUIP_SLOTS)
                worn[slot] = item;
        }
    }
    players_setMyWorn(worn[SLOT_WEAPON], worn[SLOT_HEAD]);
}

static int bonus(int which) {
    int total = 0;
    for (int i = 0; i < EQUIP_SLOTS; i++) {
        const ItemInfo* it = items_get(worn[i]);
        if (it)
            total += which == 0 ? it->damage : which == 1 ? it->accuracy : it->def;
    }
    return total;
}

static void equipmentTab(SDL_Rect r) {
    title(r, "Equipment");
    static SDL_Texture* icons[7];
    /* boxes in body order, and which equipment slot each one is */
    static const char* names[7] = {"head", "torso", "weapon", "shield", "legs", "hands", "feet"};
    static const char* labels[7] = {"Head", "Torso", "Weapon", "Shield", "Legs", "Hands", "Feet"};
    static const int slotOf[7] = {SLOT_HEAD, SLOT_TORSO, SLOT_WEAPON, SLOT_SHIELD, SLOT_LEGS, SLOT_HANDS, SLOT_FEET};
    /* laid out like a body: head on top, weapon and shield at the sides */
    static const int pos[7][2] = {{77, 30}, {77, 76}, {18, 96}, {136, 96}, {77, 122}, {18, 148}, {77, 168}};
    int hover = -1;
    for (int i = 0; i < 7; i++) {
        if (icons[i] == NULL) {
            char path[96];
            snprintf(path, sizeof(path), "data/assets/interface/equipment/%s.png", names[i]);
            icons[i] = ui_loadTexture(path);
        }
        SDL_Rect b = {r.x + pos[i][0], r.y + pos[i][1], 38, 38};
        box(b);
        int item = worn[slotOf[i]];
        SDL_Rect ic = {b.x + 3, b.y + 3, 32, 32};
        if (item)
            SDL_RenderCopy(uiRenderer, items_icon(item), NULL, &ic);
        else if (icons[i])
            SDL_RenderCopy(uiRenderer, icons[i], NULL, &ic);
        if (ui_hover(b))
            hover = i;
        ui_claim(b);
        if (item && ui_clicked(b))
            net_unequip(slotOf[i]);                      /* take it off */
    }
    /* what your equipment adds up to */
    SDL_Rect st = {r.x + 10, r.y + 216, r.w - 20, 62};
    box(st);
    ui_text(UI_FONT_SMALL, st.x + 8, st.y + 5, T_DIM, "EQUIPMENT BONUSES");
    ui_textf(UI_FONT_NORMAL, st.x + 8, st.y + 20, T_TEXT, "Damage: %+d", bonus(0));
    ui_textf(UI_FONT_NORMAL, st.x + 96, st.y + 20, T_TEXT, "DEF: %+d", bonus(2));
    ui_textf(UI_FONT_NORMAL, st.x + 8, st.y + 38, T_TEXT, "Accuracy: %+d", bonus(1));
    ui_textWrapped(UI_FONT_SMALL, r.x + 10, r.y + 284, r.w - 20, T_DIM,
                   "Click a worn item to take it off.");
    if (hover >= 0) {
        char tip[48];
        const ItemInfo* it = items_get(worn[slotOf[hover]]);
        if (it)
            snprintf(tip, sizeof(tip), "Remove %s", it->name);
        else
            snprintf(tip, sizeof(tip), "%s (empty)", labels[hover]);
        tooltip(tip);
    }
}

/* ---------------- stats ---------------- */

static int xp, xpLevel, xpNext, skillPoints, statInfo = -1;

void tabs_onStats(char** w, int n) {
    if (n < 6)
        return;
    T.level = atoi(w[1]);
    T.hp = atoi(w[2]);
    T.maxHp = atoi(w[3]);
    T.power = atoi(w[4]);
    T.maxPower = atoi(w[5]);
    if (n > 7) {
        T.cardio = atoi(w[6]);
        T.maxCardio = atoi(w[7]);
    }
    players_setMyHealth(T.hp, T.maxHp);
}

/* 593 xp, xp at this level, xp for the next, level, skill points */
void tabs_onXp(char** w, int n) {
    if (n < 6)
        return;
    xp = atoi(w[1]);
    xpLevel = atoi(w[2]);
    xpNext = atoi(w[3]);
    T.level = atoi(w[4]);
    skillPoints = atoi(w[5]);
}

/* a stat box; click it to show (or hide) what the stat does */
static int statRow(SDL_Rect r, int y, int index, const char* text, int value, int max, Uint32 color) {
    SDL_Rect b = {r.x + 10, y, r.w - 20, max > 0 ? 36 : 26};
    box(b);
    ui_claim(b);
    if (ui_hover(b))
        ui_outline(b, 0x2a2a2aff);
    ui_text(UI_FONT_NORMAL, b.x + 8, b.y + 4, T_TEXT, text);
    if (max > 0) {
        SDL_Rect bar = {b.x + 8, b.y + 22, b.w - 16, 8};
        ui_fill(bar, 0x3a3a3aff);
        int w = value <= 0 ? 0 : value >= max ? bar.w : bar.w * value / max;
        ui_fill((SDL_Rect){bar.x, bar.y, w, bar.h}, color);
        ui_outline(bar, 0x000000ff);
    }
    if (ui_clicked(b)) {
        static const char* skillOf[4] = {NULL, "health", "power", "cardio"};
        if (skillPoints > 0 && skillOf[index])
            net_chooseSkill(skillOf[index]);   /* level up: the skill you click goes up */
        else
            statInfo = statInfo == index ? -1 : index;
    }
    if (skillPoints > 0 && index > 0)
        ui_outline((SDL_Rect){b.x - 1, b.y - 1, b.w + 2, b.h + 2}, 0xffe600ff);
    return b.h + 4;
}

static const char* statHelp[4] = {
    "Your level goes up as you earn XP in fights. Each new level lets you level up a skill of your choice.",
    "How much damage you can take. It comes back slowly when you're safe. At 0 you die and go back to the start.",
    "How hard you hit. Higher Power means bigger hits and better accuracy.",
    "Cardio is your breath. It runs down while you swim; when it hits 0 you start to drown.",
};

static void statsTab(SDL_Rect r) {
    title(r, "Stats");
    char buf[48];
    int y = r.y + 32;
    snprintf(buf, sizeof(buf), "Level: %d", T.level);
    int span = xpNext - xpLevel;
    y += statRow(r, y, 0, buf, span > 0 ? xp - xpLevel : 0, span > 0 ? span : 1, 0xe0b020ff);
    snprintf(buf, sizeof(buf), "Health: %d/%d", T.hp, T.maxHp);
    y += statRow(r, y, 1, buf, T.hp, T.maxHp, 0x2fbf2fff);
    snprintf(buf, sizeof(buf), "Power: %d/%d", T.power, T.maxPower);
    y += statRow(r, y, 2, buf, T.power, T.maxPower, 0x3f7fffff);
    snprintf(buf, sizeof(buf), "Cardio: %d/%d", T.cardio, T.maxCardio);
    y += statRow(r, y, 3, buf, T.cardio, T.maxCardio, 0x30c0e0ff);
    ui_textf(UI_FONT_SMALL, r.x + 12, y, T_DIM, "XP: %d  (next level at %d)", xp, xpNext);
    y += 16;
    if (statInfo >= 0)                    /* only when you've clicked a stat */
        ui_textWrapped(UI_FONT_SMALL, r.x + 10, y + 2, r.w - 20, T_TEXT, statHelp[statInfo]);
    if (skillPoints > 0) {
        SDL_Rect pick = {r.x + 6, r.y + r.h - 44, r.w - 12, 40};
        ui_fill(pick, 0xfff3a0ff);
        ui_outline(pick, 0x7a5a00ff);
        char head[64];
        snprintf(head, sizeof(head), skillPoints > 1 ? "Level up! (%d points)" : "Level up!", skillPoints);
        ui_text(UI_FONT_SMALL, pick.x + 6, pick.y + 4, 0x3a2a00ff, head);
        ui_text(UI_FONT_SMALL, pick.x + 6, pick.y + 20, 0x3a2a00ff, "Click on the skill you want to level up.");
    }
}

/* ---------------- quests ---------------- */

static int questState[1];

void tabs_onQuest(int quest, int state) {
    if (quest >= 0 && quest < 1)
        questState[quest] = state;
}

static void questsTab(SDL_Rect r) {
    int st = questState[0];
    Uint32 col = st == 0 ? T_RED : st == 1 ? 0xffe600ff : 0x107a10ff;   /* red, yellow, green */
    if (T.questView == 0) {
        title(r, "Quest Book");
        SDL_Rect row = {r.x + 10, r.y + 40, r.w - 20, 20};
        ui_claim(row);
        int h = ui_hover(row);
        ui_text(UI_FONT_NORMAL, row.x + 5, row.y + 3, 0x000000c0, "Tutorial");   /* shadow: yellow stays readable */
        ui_text(UI_FONT_NORMAL, row.x + 4, row.y + 2, col, "Tutorial");
        if (h)
            ui_line(row.x + 4, row.y + 17, row.x + 4 + ui_textWidth(UI_FONT_NORMAL, "Tutorial"), row.y + 17, col);
        if (ui_clicked(row))
            T.questView = 1;
        ui_textWrapped(UI_FONT_SMALL, r.x + 10, r.y + 270, r.w - 20, T_DIM, "Red: not started.  Yellow: started.  Green: done.");
    } else {
        if (ui_button((SDL_Rect){r.x + 8, r.y + 8, 28, 24}, "<"))
            T.questView = 0;
        ui_text(UI_FONT_BIG, r.x + 45, r.y + 9, 0x000000c0, "Tutorial");
        ui_text(UI_FONT_BIG, r.x + 44, r.y + 8, col, "Tutorial");
        const char* text = st == 0 ? "Speak to the Tour Guide to begin this quest."
                         : st == 1 ? "The Tour Guide gave me a sword and asked me to defeat the raccoon in the chunk "
                                     "just south of him, then bring him its tail."
                                   : "I brought the Tour Guide a raccoon tail and he made me a Raccoon Tail Hat. Quest complete!";
        ui_textWrapped(UI_FONT_NORMAL, r.x + 10, r.y + 46, r.w - 20, T_TEXT, text);
    }
}

/* ---------------- messages ---------------- */

int tabs_unreadMessages(void) {
    int n = 0;
    for (int i = 0; i < T.nConvos; i++)
        n += T.convos[i].unread;
    return n;
}

static int convoIndex(const char* name) {
    for (int i = 0; i < T.nConvos; i++) {
        if (strcmp(T.convos[i].name, name) == 0)
            return i;
    }
    return -1;
}

/* moves (or adds) a conversation to the top of the list */
static int convoToTop(const char* name) {
    int i = convoIndex(name);
    int unread = 0;
    if (i >= 0) {
        unread = T.convos[i].unread;
        memmove(&T.convos[i], &T.convos[i + 1], (T.nConvos - i - 1) * sizeof(T.convos[0]));
        T.nConvos--;
    }
    if (T.nConvos >= MAX_CONVOS)
        T.nConvos = MAX_CONVOS - 1;
    memmove(&T.convos[1], &T.convos[0], T.nConvos * sizeof(T.convos[0]));
    snprintf(T.convos[0].name, sizeof(T.convos[0].name), "%s", name);
    T.convos[0].unread = unread;
    T.nConvos++;
    return 0;
}

/* 571 other,unread|... */
void tabs_onPmList(char* data) {
    T.nConvos = 0;
    if (strcmp(data, "-") == 0)
        return;
    char* save = NULL;
    for (char* e = strtok_r(data, "|", &save); e && T.nConvos < MAX_CONVOS; e = strtok_r(NULL, "|", &save)) {
        char name[16];
        int unread;
        if (sscanf(e, "%15[^,],%d", name, &unread) == 2) {
            snprintf(T.convos[T.nConvos].name, sizeof(T.convos[0].name), "%s", name);
            T.convos[T.nConvos].unread = unread;
            T.nConvos++;
        }
    }
}

static void addMsg(long when, int mine, const char* text) {
    if (T.nMsgs == MAX_MSGS) {
        memmove(&T.msgs[0], &T.msgs[1], (MAX_MSGS - 1) * sizeof(Msg));
        T.nMsgs--;
    }
    Msg* m = &T.msgs[T.nMsgs++];
    m->when = when;
    m->mine = mine;
    snprintf(m->text, sizeof(m->text), "%s", text);
    T.msgScroll = 0;
}

/* 572 other ; time~from~text|... */
void tabs_onPmHistory(char** w, int n) {
    if (n < 3 || strcmp(w[1], T.other) != 0)
        return;
    T.nMsgs = 0;
    T.loadingConvo = 0;
    int i = convoIndex(T.other);
    if (i >= 0)
        T.convos[i].unread = 0;
    if (strcmp(w[2], "-") == 0)
        return;
    char* save = NULL;
    for (char* e = strtok_r(w[2], "|", &save); e; e = strtok_r(NULL, "|", &save)) {
        char* parts[3];
        if (splitExact(e, "~", parts, 3) < 3)
            continue;
        addMsg(atol(parts[0]), strcmp(parts[1], yourPlayer->playerName) == 0, parts[2]);
    }
}

/* 573 from ; to ; time ; text */
void tabs_onPmNew(char** w, int n) {
    if (n < 5)
        return;
    int mine = strcmp(w[1], yourPlayer->playerName) == 0;
    const char* other = mine ? w[2] : w[1];
    convoToTop(other);
    int viewing = T.msgView == 2 && strcmp(T.other, other) == 0;
    if (viewing) {
        addMsg(atol(w[3]), mine, w[4]);
        if (!mine)
            net_openConvo(other);          /* marks it read on the server */
    } else if (!mine) {
        T.convos[0].unread++;
        ui_toast(1, "New message from %s.", other);
    }
}

void tabs_onPlayerExists(char** w, int n) {
    if (n < 3 || !T.checking || strcmp(w[1], T.prompt) != 0)
        return;
    T.checking = 0;
    if (atoi(w[2])) {
        snprintf(T.other, sizeof(T.other), "%s", T.prompt);
        T.msgView = 2;
        T.nMsgs = 0;
        T.loadingConvo = 1;
        T.draft[0] = '\0';
        T.convoErr[0] = '\0';
        net_openConvo(T.other);
        ui.focus = T.draft;
    } else if (strcmp(T.prompt, yourPlayer->playerName) == 0) {
        snprintf(T.promptErr, sizeof(T.promptErr), "You can't message yourself.");
    } else {
        snprintf(T.promptErr, sizeof(T.promptErr), "That player does not exist.");
    }
}

static void openConvo(const char* name) {
    snprintf(T.other, sizeof(T.other), "%s", name);
    T.msgView = 2;
    T.nMsgs = 0;
    T.loadingConvo = 1;
    T.draft[0] = '\0';
    T.convoErr[0] = '\0';
    net_openConvo(name);
    ui.focus = T.draft;                    /* ready to type a reply */
}

static void sendDraft(void) {
    size_t len = strlen(T.draft);
    while (len > 0 && T.draft[len - 1] == ' ')
        T.draft[--len] = '\0';
    if (len == 0)
        return;
    net_sendPm(T.other, T.draft);
    T.draft[0] = '\0';
    T.convoErr[0] = '\0';
}

static void chatBubble(int x, int y, Uint32 c) {
    ui_fill((SDL_Rect){x, y, 14, 9}, c);
    ui_outline((SDL_Rect){x, y, 14, 9}, 0x000000ff);
    ui_line(x + 3, y + 9, x + 3, y + 12, 0x000000ff);
    ui_line(x + 3, y + 12, x + 6, y + 9, 0x000000ff);
}

static void messagesList(SDL_Rect r) {
    title(r, "Messages");
    if (ui_button((SDL_Rect){r.x + 10, r.y + 34, r.w - 20, 26}, "Message player")) {
        T.msgView = 1;
        T.prompt[0] = '\0';
        T.promptErr[0] = '\0';
        T.checking = 0;
        ui.focus = T.prompt;
    }
    SDL_Rect list = {r.x + 6, r.y + 68, r.w - 12, r.h - 74};
    ui_claim(list);
    if (T.nConvos == 0) {
        ui_textWrapped(UI_FONT_SMALL, list.x + 4, list.y + 6, list.w - 8, T_DIM,
                       "No conversations yet. Messages you send or get will show up here.");
        return;
    }
    int rowH = 34, rows = list.h / rowH;
    ui_scrollRegion(list);
    if (ui_hover(list) && ui.wheel) {
        T.listScroll -= ui.wheel;
        ui.wheel = 0;
    }
    if (T.listScroll > T.nConvos - rows) T.listScroll = T.nConvos - rows;
    if (T.listScroll < 0) T.listScroll = 0;
    for (int k = 0; k < rows && T.listScroll + k < T.nConvos; k++) {
        int i = T.listScroll + k;
        SDL_Rect row = {list.x, list.y + k * rowH, list.w, rowH - 4};
        int h = ui_hover(row);
        ui_fill(row, h ? 0xa6a6a6ff : T_BOX);
        ui_outline(row, T_EDGE);
        ui_text(UI_FONT_NORMAL, row.x + 8, row.y + 3, T_TEXT, T.convos[i].name);
        if (T.convos[i].unread > 0) {
            char note[32];
            snprintf(note, sizeof(note), "%d new message%s", T.convos[i].unread, T.convos[i].unread == 1 ? "" : "s");
            ui_text(UI_FONT_SMALL, row.x + 8, row.y + 17, 0x7a5a00ff, note);
            chatBubble(row.x + row.w - 22, row.y + 9, 0xffe14aff);
        } else {
            chatBubble(row.x + row.w - 22, row.y + 9, 0xe6e6e6ff);
        }
        if (ui_clicked(row))
            openConvo(T.convos[i].name);
    }
}

static void messagesPrompt(SDL_Rect r) {
    if (T.checking && SDL_GetTicks() - T.checkingAt > 5000) {
        T.checking = 0;
        snprintf(T.promptErr, sizeof(T.promptErr), "No answer from the server. Try again.");
    }
    title(r, "Message player");
    ui_text(UI_FONT_SMALL, r.x + 10, r.y + 36, T_DIM, "Player name:");
    int enter = ui_textField((SDL_Rect){r.x + 10, r.y + 52, r.w - 20, 26}, T.prompt, sizeof(T.prompt), UI_FILTER_USERNAME, "e.g. kane");
    int half = (r.w - 24) / 2;
    if ((ui_buttonEx((SDL_Rect){r.x + 10, r.y + 86, half, 26}, T.checking ? "..." : "Open", !T.checking, 1) || enter) && !T.checking) {
        T.promptErr[0] = '\0';
        if (T.prompt[0] == '\0') {
            snprintf(T.promptErr, sizeof(T.promptErr), "Type a player's name first.");
        } else {
            T.checking = 1;
            T.checkingAt = SDL_GetTicks();
            net_checkPlayer(T.prompt);
        }
    }
    if (ui_button((SDL_Rect){r.x + 14 + half, r.y + 86, half, 26}, "Cancel")) {
        T.msgView = 0;
        ui.focus = NULL;
    }
    if (T.promptErr[0])
        ui_textWrapped(UI_FONT_NORMAL, r.x + 10, r.y + 122, r.w - 20, T_RED, T.promptErr);
}

typedef struct { char text[160]; int mine; int first; } Line;

static void messagesConvo(SDL_Rect r) {
    if (ui_button((SDL_Rect){r.x + 8, r.y + 8, 28, 24}, "<")) {
        T.msgView = 0;
        ui.focus = NULL;
        return;
    }
    ui_text(UI_FONT_BIG, r.x + 44, r.y + 9, T_TEXT, T.other);
    SDL_Rect view = {r.x + 6, r.y + 38, r.w - 12, r.h - 82};
    ui_claim(view);
    ui_fill(view, 0x8c8c8cff);
    ui_outline(view, T_EDGE);
    /* wrap every message into lines */
    static Line lines[MAX_MSGS * 4];
    int n = 0;
    int width = view.w - 12;
    for (int i = 0; i < T.nMsgs && n < MAX_MSGS * 4 - 4; i++) {
        char full[160];
        snprintf(full, sizeof(full), "%s: %s", T.msgs[i].mine ? "You" : T.other, T.msgs[i].text);
        const char* p = full;
        int first = 1;
        while (*p && n < MAX_MSGS * 4) {
            int len = 0, lastSpace = -1;
            char buf[160];
            while (p[len] && len < 158) {
                buf[len] = p[len];
                buf[len + 1] = '\0';
                if (ui_textWidth(UI_FONT_SMALL, buf) > width && len > 0) break;
                if (p[len] == ' ') lastSpace = len;
                len++;
            }
            int take = len;
            if (p[len] && lastSpace > 0) take = lastSpace + 1;
            memcpy(lines[n].text, p, take);
            lines[n].text[take] = '\0';
            lines[n].mine = T.msgs[i].mine;
            lines[n].first = first;
            first = 0;
            n++;
            p += take;
            if (take == 0) break;
        }
    }
    int lh = ui_fontHeight(UI_FONT_SMALL) + 1;
    int rows = (view.h - 8) / lh;
    ui_scrollRegion(view);
    if (ui_hover(view) && ui.wheel) {
        T.msgScroll += ui.wheel;
        ui.wheel = 0;
    }
    if (T.msgScroll > n - rows) T.msgScroll = n - rows;
    if (T.msgScroll < 0) T.msgScroll = 0;
    int start = n - rows - T.msgScroll;
    if (start < 0) start = 0;
    int y = view.y + 4;
    SDL_RenderSetClipRect(uiRenderer, &view);
    for (int i = start; i < n && i < start + rows; i++) {
        ui_text(UI_FONT_SMALL, view.x + 6, y, lines[i].mine ? 0x10306aff : 0x6a1010ff, lines[i].text);
        y += lh;
    }
    SDL_RenderSetClipRect(uiRenderer, NULL);
    if (T.loadingConvo)
        ui_text(UI_FONT_SMALL, view.x + 6, view.y + 4, T_DIM, "Loading...");
    else if (T.nMsgs == 0)
        ui_textWrapped(UI_FONT_SMALL, view.x + 6, view.y + 4, view.w - 12, T_DIM, "No messages yet. Say hi!");
    if (T.convoErr[0])
        ui_textWrapped(UI_FONT_SMALL, r.x + 8, view.y + view.h - 30, r.w - 16, T_RED, T.convoErr);
    SDL_Rect field = {r.x + 6, r.y + r.h - 38, r.w - 62, 28};
    if (ui_textField(field, T.draft, sizeof(T.draft), UI_FILTER_FREE, "Type a message"))
        sendDraft();
    if (ui_button((SDL_Rect){r.x + r.w - 52, r.y + r.h - 38, 46, 28}, "Send"))
        sendDraft();
}

static void messagesTab(SDL_Rect r) {
    if (T.msgView == 1) messagesPrompt(r);
    else if (T.msgView == 2) messagesConvo(r);
    else messagesList(r);
}

/* ---------------- music ---------------- */

static void musicTab(SDL_Rect r) {
    title(r, "Music Player");
    SDL_Rect now = {r.x + 10, r.y + 36, r.w - 20, 30};
    box(now);
    ui_text(UI_FONT_SMALL, now.x + 8, now.y + 8, T_DIM, "Nothing playing");
    const char* controls[4] = {"|<", ">", "||", ">|"};
    int bw = (r.w - 20 - 12) / 4;
    for (int i = 0; i < 4; i++)
        ui_buttonEx((SDL_Rect){r.x + 10 + i * (bw + 4), r.y + 74, bw, 26}, controls[i], 0, 0);
    SDL_Rect list = {r.x + 10, r.y + 110, r.w - 20, r.h - 120};
    box(list);
    ui_text(UI_FONT_NORMAL, list.x + 8, list.y + 8, T_DIM, "No songs yet");
}

/* ---------------- settings (wrench) ---------------- */

static void settingsTab(SDL_Rect r) {
    builder_renderSettings(r);
}

/* ---------------- information ---------------- */

void tabs_onAccount(char** w, int n) {
    if (n < 3)
        return;
    /* the first thing sent at each login: start this session clean */
    tabs_reset();
    minimap_reset();
    if (mainGUI && mainGUI->gameState && mainGUI->gameState->gameHUD)
        switchToMenu(mainGUI->gameState->gameHUD, COMBAT_MENU_ID);
    snprintf(T.account, sizeof(T.account), "%s", w[1]);
    T.created = atol(w[2]);
}

void tabs_onResult(int ok, const char* kind, const char* msg) {
    if (strcmp(kind, "password") == 0) {
        T.pwWaiting = 0;
        T.pwOk = ok;
        snprintf(T.pwStatus, sizeof(T.pwStatus), "%s", msg);
        if (ok) {
            T.pwForm = 0;
            T.pwOld[0] = T.pwNew[0] = T.pwNew2[0] = '\0';
        }
    } else if (strcmp(kind, "pm") == 0) {
        snprintf(T.convoErr, sizeof(T.convoErr), "%s", msg);
    }
}

static void infoTab(SDL_Rect r) {
    title(r, "Information");
    int y = r.y + 34;
    ui_textf(UI_FONT_NORMAL, r.x + 10, y, T_TEXT, "Account: %s", T.account[0] ? T.account : yourPlayer->playerName);
    y += 18;
    char date[40];
    if (T.created > 0) {
        time_t t = (time_t)T.created;
        strftime(date, sizeof(date), "%b %d, %Y", localtime(&t));
    } else {
        snprintf(date, sizeof(date), "before Nov 2026");
    }
    ui_textf(UI_FONT_NORMAL, r.x + 10, y, T_TEXT, "Created: %s", date);
    y += 24;
    if (!T.pwForm) {
        if (ui_button((SDL_Rect){r.x + 10, y, r.w - 20, 24}, "Change password")) {
            T.pwForm = 1;
            T.pwStatus[0] = '\0';
            ui.focus = T.pwOld;
        }
        y += 28;
        if (T.pwStatus[0]) {
            ui_textWrapped(UI_FONT_SMALL, r.x + 10, y, r.w - 20, T.pwOk ? 0x105a10ff : T_RED, T.pwStatus);
            y += 16;
        }
    } else {
        ui_text(UI_FONT_SMALL, r.x + 10, y, T_DIM, "Current password");
        ui_textField((SDL_Rect){r.x + 10, y + 13, r.w - 20, 22}, T.pwOld, sizeof(T.pwOld), UI_FILTER_PASSWORD, NULL);
        y += 38;
        ui_text(UI_FONT_SMALL, r.x + 10, y, T_DIM, "New password");
        ui_textField((SDL_Rect){r.x + 10, y + 13, r.w - 20, 22}, T.pwNew, sizeof(T.pwNew), UI_FILTER_PASSWORD, NULL);
        y += 38;
        ui_text(UI_FONT_SMALL, r.x + 10, y, T_DIM, "New password again");
        int enter = ui_textField((SDL_Rect){r.x + 10, y + 13, r.w - 20, 22}, T.pwNew2, sizeof(T.pwNew2), UI_FILTER_PASSWORD, NULL);
        y += 40;
        int half = (r.w - 24) / 2;
        if ((ui_buttonEx((SDL_Rect){r.x + 10, y, half, 24}, T.pwWaiting ? "..." : "Save", !T.pwWaiting, 1) || enter) && !T.pwWaiting) {
            T.pwOk = 0;
            if (!T.pwOld[0] || !T.pwNew[0])
                snprintf(T.pwStatus, sizeof(T.pwStatus), "Fill in both passwords.");
            else if (strcmp(T.pwNew, T.pwNew2) != 0)
                snprintf(T.pwStatus, sizeof(T.pwStatus), "The new passwords don't match.");
            else {
                T.pwWaiting = 1;
                T.pwStatus[0] = '\0';
                net_changePassword(T.pwOld, T.pwNew);
            }
        }
        if (ui_button((SDL_Rect){r.x + 14 + half, y, half, 24}, "Cancel")) {
            T.pwForm = 0;
            T.pwStatus[0] = '\0';
            T.pwOld[0] = T.pwNew[0] = T.pwNew2[0] = '\0';
            ui.focus = NULL;
        }
        y += 28;
        if (T.pwStatus[0])
            ui_textWrapped(UI_FONT_SMALL, r.x + 10, y, r.w - 20, T_RED, T.pwStatus);
        return;                            /* the form needs the room */
    }
    ui_line(r.x + 10, y, r.x + r.w - 10, y, T_EDGE);
    y += 8;
    ui_textf(UI_FONT_NORMAL, r.x + 10, y, T_TEXT, "Game version %s", GAME_VERSION);
    y += 17;
    ui_textf(UI_FONT_SMALL, r.x + 10, y, T_DIM, "Updated %s", GAME_UPDATED);
    y += 18;
    ui_textWrapped(UI_FONT_SMALL, r.x + 10, y, r.w - 20, T_TEXT, GAME_UPDATE_NOTES);
}

/* ---------------- log out ---------------- */

static void exitTab(SDL_Rect r) {
    title(r, "Log out");
    ui_textWrapped(UI_FONT_NORMAL, r.x + 10, r.y + 36, r.w - 20, T_TEXT, "Thanks for playing! Your character and everything you built are saved. Logging out takes you back to the login screen.");
    if (ui_button((SDL_Rect){r.x + 10, r.y + 90, r.w - 20, 32}, "Log out")) {
        players_clear();
        sendLogoutRequest();
    }
}

void tabs_render(int tab) {
    SDL_Rect r = area();
    ui_claim(r);
    switch (tab) {
        case COMBAT_MENU_ID: combatTab(r); break;
        case SKILL_MENU_ID: inventoryTab(r); break;       /* the "stuff" sack */
        case INVENTORY_MENU_ID: equipmentTab(r); break;   /* the helmet */
        case EQUIPMENT_MENU_ID: statsTab(r); break;       /* the graph */
        case ADVENTURE_MENU_ID: questsTab(r); break;      /* the book */
        case CHAT_MENU_ID: messagesTab(r); break;
        case MUSIC_MENU_ID: musicTab(r); break;
        case SETTINGS_MENU_ID: settingsTab(r); break;
        case PLAYERINFO_MENU_ID: infoTab(r); break;
        case LOGOUT_MENU_ID: exitTab(r); break;
        default: break;
    }
}
