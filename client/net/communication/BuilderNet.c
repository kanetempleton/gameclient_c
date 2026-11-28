#include "BuilderNet.h"
#include "SendMessage.h"
#include "../../gfx/ui/Library.h"
#include "../../gfx/ui/UI.h"
#include "../../gfx/state/game/builder/Builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "SDL2/SDL.h"

#define SPLIT ";+;"

int splitExact(char* s, const char* delim, char** out, int max) {
    int n = 0;
    size_t dl = strlen(delim);
    if (s == NULL || max <= 0)
        return 0;
    out[n++] = s;
    while (n < max) {
        char* hit = strstr(s, delim);
        if (hit == NULL)
            break;
        *hit = '\0';
        s = hit + dl;
        out[n++] = s;
    }
    return n;
}

static void sendf(const char* fmt, ...) {
    static char buf[4000];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    messageToServer(buf);
}

void net_requestCatalog(void) { sendf("552"); }
/* Art is fetched on demand. Requests are queued and sent a few ids at a
 * time, a few times a second: the website's relay disconnects anyone
 * sending more than 60 messages a second, and opening the world map can
 * suddenly need dozens of pictures. */
#define ART_QUEUE 4096
static int tileQueue[ART_QUEUE], npcQueue[ART_QUEUE];
static int tileQ = 0, npcQ = 0;

void net_requestTileArt(int id) { if (tileQ < ART_QUEUE) tileQueue[tileQ++] = id; }
void net_requestNpcArt(int id) { if (npcQ < ART_QUEUE) npcQueue[npcQ++] = id; }

static void flushQueue(const char* code, int* q, int* len) {
    char buf[256];
    int n = *len < 9 ? *len : 9, off = snprintf(buf, sizeof(buf), "%s", code);
    for (int i = 0; i < n; i++)
        off += snprintf(buf + off, sizeof(buf) - off, SPLIT "%d", q[i]);
    messageToServer(buf);
    memmove(q, q + n, (*len - n) * sizeof(int));
    *len -= n;
}

void net_pump(void) {
    static Uint32 last = 0;
    Uint32 now = SDL_GetTicks();
    if ((tileQ == 0 && npcQ == 0) || now - last < 120)
        return;
    last = now;
    if (tileQ > 0) flushQueue("543", tileQueue, &tileQ);
    if (npcQ > 0) flushQueue("545", npcQueue, &npcQ);
}

void net_resetQueues(void) { tileQ = npcQ = 0; }
void net_saveChunk(int section, const char* data) { sendf("541" SPLIT "%d" SPLIT "%s", section, data); }
void net_createTile(int walk, int slow, int dps, int swim, const char* name, const char* art) {
    sendf("542" SPLIT "%d,%d,%d,%d" SPLIT "%s" SPLIT "%s", walk ? 1 : 0, slow, dps, swim ? 1 : 0, name, art);
}
void net_editTile(int id, int walk, int slow, int dps, int swim, const char* name, const char* art) {
    sendf("559" SPLIT "%d" SPLIT "%d,%d,%d,%d" SPLIT "%s" SPLIT "%s", id, walk ? 1 : 0, slow, dps, swim ? 1 : 0,
          name, art ? art : "-");
}
void net_editNpc(int id, int level, int hp, int talk, int attack, const char* name, const char* art, const char* move) {
    sendf("540" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d%d" SPLIT "%s" SPLIT "%s" SPLIT "%s", id, level, hp,
          talk ? 1 : 0, attack ? 1 : 0, name, art ? art : "-", move);
}
void net_createNpc(int level, int hp, int talk, int attack, const char* name, const char* art, const char* move) {
    sendf("544" SPLIT "%d" SPLIT "%d" SPLIT "%d%d" SPLIT "%s" SPLIT "%s" SPLIT "%s", level, hp, talk ? 1 : 0, attack ? 1 : 0,
          name, art, move);
}
void net_spawnNpc(int type, int x, int y, const char* d) {
    sendf("546" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%s", type, x, y, (d && *d) ? d : "-");
}
void net_removeNpc(int key) { sendf("547" SPLIT "%d", key); }
void net_setDialogue(int key, const char* d) { sendf("551" SPLIT "%d" SPLIT "%s", key, (d && *d) ? d : "-"); }
void net_talkTo(int key) { sendf("548" SPLIT "%d", key); }
void net_dialogueAction(int key, int action) { sendf("585" SPLIT "%d" SPLIT "%d", key, action); }
void net_equip(int slot) { sendf("580" SPLIT "%d", slot); }
void net_unequip(int slot) { sendf("581" SPLIT "%d", slot); }
void net_attack(int key) { sendf("582" SPLIT "%d", key); }
void net_pickUp(int id) { sendf("583" SPLIT "%d", id); }
void net_chooseSkill(const char* skill) { sendf("584" SPLIT "%s", skill); }
void net_fetchDialogue(int key) { sendf("548" SPLIT "%d" SPLIT "edit", key); }
void net_requestWorldMap(void) { sendf("549"); }
void net_travel(int section) { sendf("550" SPLIT "%d", section); }
void net_setLook(const char* look) { sendf("553" SPLIT "%s", look); }
void net_requestMinimap(void) { sendf("554"); }
void net_checkPlayer(const char* name) { sendf("555" SPLIT "%s", name); }
void net_sendPm(const char* to, const char* text) { sendf("556" SPLIT "%s" SPLIT "%s", to, text); }
void net_openConvo(const char* other) { sendf("557" SPLIT "%s", other); }
void net_changePassword(const char* o, const char* n) { sendf("558" SPLIT "%s" SPLIT "%s", o, n); }

int builderNet_handle(char* msg) {
    if (strlen(msg) < 3 || (msg[3] != ';' && msg[3] != '\0'))
        return 0;
    char code[4] = {msg[0], msg[1], msg[2], '\0'};
    int c = atoi(code);
    if (!((c >= 530 && c <= 537) || (c >= 560 && c <= 599)))
        return 0;
    char* w[16];
    int n = splitExact(msg, SPLIT, w, 16);
    switch (c) {
        case 530: npcs_onHere(w, n); break;
        case 531: if (n > 1) npcs_onGone(atoi(w[1])); break;
        case 532: if (n > 2) dialogue_onReceived(atoi(w[1]), w[2]); break;
        case 560: if (n > 1) lib_onTileCatalog(w[1]); break;
        case 561: if (n > 2) lib_onTileArt(atoi(w[1]), w[2]); break;
        case 562:
            if (n > 5)
                builder_onChunkStatus(atoi(w[1]), atoi(w[2]), atoi(w[3]), atoi(w[4]), w[5]);
            break;
        case 563:
            if (n > 4)
                builder_onResult(atoi(w[1]), w[2], atoi(w[3]), w[4]);
            break;
        case 564: if (n > 1) lib_onNpcCatalog(w[1]); break;
        case 565: if (n > 2) lib_onNpcArt(atoi(w[1]), w[2]); break;
        case 566: worldMap_onMessage(w, n); break;
        case 533: players_onHere(w, n); break;
        case 534: if (n > 1) players_onGone(atoi(w[1])); break;
        case 537:
            if (n > 2) {
                players_setMyLook(w[1]);
                if (atoi(w[2]) == 0)
                    customize_open(1);     /* first login: make your character */
            }
            break;
        case 567: minimap_onData(w, n); break;
        case 568: if (n > 1) tabs_onInventory(w[1]); break;
        case 569: tabs_onStats(w, n); break;
        case 570: tabs_onPlayerExists(w, n); break;
        case 571: if (n > 1) tabs_onPmList(w[1]); break;
        case 572: tabs_onPmHistory(w, n); break;
        case 573: tabs_onPmNew(w, n); break;
        case 574: tabs_onAccount(w, n); break;
        case 575: players_onHit(w, n); break;
        case 576: players_onDied(); break;
        case 577: if (n > 1) tabs_onEquipment(w[1]); break;
        case 578: ground_onItem(w, n); break;
        case 579: if (n > 1) ground_onGone(atoi(w[1])); break;
        case 590: combat_onAnim(w, n); break;
        case 591: npcs_onHit(w, n); break;
        case 593: tabs_onXp(w, n); break;
        case 594: if (n > 2) tabs_onQuest(atoi(w[1]), atoi(w[2])); break;
    }
    return 1;
}
