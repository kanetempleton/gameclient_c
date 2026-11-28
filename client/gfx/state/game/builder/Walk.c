#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/SendMessage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Click-to-walk. A path is found inside the chunk you're in, then walked
 * one step at a time, exactly like pressing the arrow keys: each step is
 * sent to the server, and the next one goes once the server has moved you. */

#define CT (MAP_WIDTH * MAP_HEIGHT)
#define STEP_MS 150                      /* time between steps */
#define STUCK_MS 1500                    /* no answer for a step: give up */

static struct {
    int active;
    int path[CT];                        /* local cell indexes, in order */
    int len, next;
    int section;
    int npcKey;                          /* walking up to talk to this NPC, or -1 */
    int waiting;                         /* a step was sent, not answered yet */
    Uint32 sentAt;
    int destX, destY;                    /* world coords of the end of the path */
} W = {.npcKey = -1};

static int mySection(void) {
    return computeMapDataSection(*(yourPlayer->absX), *(yourPlayer->absY));
}

static int baseX(void) { return (*(yourPlayer->absX) / MAP_WIDTH) * MAP_WIDTH; }
static int baseY(void) { return (*(yourPlayer->absY) / MAP_HEIGHT) * MAP_HEIGHT; }

static int walkableCell(int cell) {
    char* m = mainGUI->gameState->gameMap->mapstring;
    if (m == NULL || cell < 0 || cell >= CT)
        return 0;
    char code[4] = {m[3 * cell], m[3 * cell + 1], m[3 * cell + 2], '\0'};
    return tiles_walkable((int)strtol(code, NULL, 36));
}

void walk_stop(void) {
    W.active = 0;
    W.npcKey = -1;
    W.waiting = 0;
}

int walk_isActive(void) { return W.active; }

/* Breadth-first search from where you stand. goal(cell) says which cells
 * count as arriving. If none can be reached, walks to the reachable cell
 * closest to (tx, ty) instead. Returns 1 if there's somewhere to walk. */
static int plan(int (*goal)(int cell, int tx, int ty), int tx, int ty) {
    int start = (*(yourPlayer->absY) % MAP_HEIGHT) * MAP_WIDTH + *(yourPlayer->absX) % MAP_WIDTH;
    int prev[CT], dist[CT], queue[CT], head = 0, tail = 0;
    for (int i = 0; i < CT; i++)
        prev[i] = -2, dist[i] = -1;
    prev[start] = -1;
    dist[start] = 0;
    queue[tail++] = start;
    int found = -1;
    int best = start, bestD2 = 1 << 30;
    while (head < tail) {
        int c = queue[head++];
        int cx = c % MAP_WIDTH, cy = c / MAP_WIDTH;
        if (goal(c, tx, ty)) {
            found = c;
            break;
        }
        int d2 = (cx - tx) * (cx - tx) + (cy - ty) * (cy - ty);
        if (d2 < bestD2) {                 /* first found = fewest steps among equally close */
            bestD2 = d2;
            best = c;
        }
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < 0 || ny < 0 || nx >= MAP_WIDTH || ny >= MAP_HEIGHT)
                continue;
            int nc = ny * MAP_WIDTH + nx;
            if (dist[nc] >= 0 || !walkableCell(nc))
                continue;
            dist[nc] = dist[c] + 1;
            prev[nc] = c;
            queue[tail++] = nc;
        }
    }
    int end = found >= 0 ? found : best;
    W.len = 0;
    W.next = 0;
    for (int c = end; c != start && c >= 0; c = prev[c])
        W.path[W.len++] = c;
    for (int i = 0; i < W.len / 2; i++) {  /* it was collected backwards */
        int t = W.path[i];
        W.path[i] = W.path[W.len - 1 - i];
        W.path[W.len - 1 - i] = t;
    }
    W.section = mySection();
    W.waiting = 0;
    W.destX = baseX() + end % MAP_WIDTH;
    W.destY = baseY() + end / MAP_WIDTH;
    W.active = W.len > 0;
    return W.active;
}

static int isCell(int cell, int tx, int ty) {
    return cell == ty * MAP_WIDTH + tx;
}

/* next to the NPC (diagonals count), but not on top of it */
static int nextTo(int cell, int tx, int ty) {
    int dx = abs(cell % MAP_WIDTH - tx), dy = abs(cell / MAP_WIDTH - ty);
    return dx <= 1 && dy <= 1 && (dx || dy);
}

static int closeEnough(ScreenNpc* n) {
    int dx = abs(*(yourPlayer->absX) - n->x), dy = abs(*(yourPlayer->absY) - n->y);
    return dx <= 1 && dy <= 1;
}

void walk_to(int wx, int wy) {
    walk_stop();
    if (computeMapDataSection(wx, wy) != mySection())
        return;
    int tx = wx % MAP_WIDTH, ty = wy % MAP_HEIGHT;
    if (!walkableCell(ty * MAP_WIDTH + tx))
        return;                            /* can't stand there: do nothing */
    dialogueBox_close();
    plan(isCell, tx, ty);
}

void walk_toNpc(ScreenNpc* n) {
    walk_stop();
    if (closeEnough(n)) {
        npcs_click(n);
        return;
    }
    dialogueBox_close();
    if (plan(nextTo, n->x % MAP_WIDTH, n->y % MAP_HEIGHT))
        W.npcKey = n->key;
    else
        ui_toast(0, "You can't reach %s from here.", n->name);
}

static void arrived(void) {
    int key = W.npcKey;
    walk_stop();
    if (key < 0)
        return;
    ScreenNpc* n = npcs_get(key);
    if (n == NULL)
        return;
    if (closeEnough(n))
        npcs_click(n);
    else
        ui_toast(0, "You can't reach %s from here.", n->name);
}

/* called every frame */
void walk_update(void) {
    if (!W.active)
        return;
    if (mySection() != W.section || builder_modalOpen()) {
        walk_stop();
        return;
    }
    int here = (*(yourPlayer->absY) % MAP_HEIGHT) * MAP_WIDTH + *(yourPlayer->absX) % MAP_WIDTH;
    Uint32 now = SDL_GetTicks();
    if (W.waiting) {
        if (here == W.path[W.next]) {      /* the server moved us */
            W.waiting = 0;
            W.next++;
            if (W.next >= W.len) {
                arrived();
                return;
            }
        } else if (now - W.sentAt > STUCK_MS) {
            walk_stop();                   /* blocked (the map changed?) */
            return;
        } else {
            return;
        }
    }
    if (now - W.sentAt < STEP_MS)
        return;
    int to = W.path[W.next];
    int dx = abs(to % MAP_WIDTH - here % MAP_WIDTH), dy = abs(to / MAP_WIDTH - here / MAP_WIDTH);
    if (dx + dy != 1) {                    /* we were moved somewhere else */
        walk_stop();
        return;
    }
    sendUpdatePlayerCoordinatesRequest(baseX() + to % MAP_WIDTH, baseY() + to / MAP_WIDTH);
    W.waiting = 1;
    W.sentAt = now;
}

/* a small marker where you're walking to */
void walk_render(void) {
    if (!W.active || computeMapDataSection(W.destX, W.destY) != mySection())
        return;
    int x = (W.destX % MAP_WIDTH) * TILE_SIZE, y = (W.destY % MAP_HEIGHT) * TILE_SIZE;
    for (int i = 0; i < 2; i++) {
        ui_line(x + 10 + i, y + 10, x + 21 + i, y + 21, 0xffe000ff);
        ui_line(x + 21 + i, y + 10, x + 10 + i, y + 21, 0xffe000ff);
    }
}
