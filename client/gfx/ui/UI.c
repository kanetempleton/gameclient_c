#include "UI.h"
#include "SDL2/SDL_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdarg.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

UIState ui;
SDL_Renderer* uiRenderer = NULL;
int ui_mobile = 0;                     /* a phone or tablet (set by the web page) */

/* Text fields drawn this frame. On the website the page opens the phone's
 * keyboard when one of these is tapped (it can only do that inside the
 * tap's own event handler, so it needs to know where they are). */
#define MAX_TEXT_RECTS 24
static SDL_Rect textRects[MAX_TEXT_RECTS];
static int nTextRects = 0;

/* Lists that scroll. On a touch screen, dragging inside one scrolls it
 * (a tap without dragging still clicks). */
#define MAX_SCROLLS 8
static SDL_Rect scrolls[MAX_SCROLLS], prevScrolls[MAX_SCROLLS];
static int nScrolls = 0, nPrevScrolls = 0;
static struct {
    int active, moved, startX, startY, lastY, accum;
} drag;
static int releaseHover = 0;           /* touch: nothing stays "hovered" after a tap */

void ui_textRect(SDL_Rect r) {
    if (nTextRects < MAX_TEXT_RECTS)
        textRects[nTextRects++] = r;
}

void ui_scrollRegion(SDL_Rect r) {
    if (nScrolls < MAX_SCROLLS)
        scrolls[nScrolls++] = r;
}

/* events collected between frames */
static UIState pend;

#define MAX_CLAIMS 96
static SDL_Rect claims[MAX_CLAIMS], prevClaims[MAX_CLAIMS];
static int nClaims = 0, nPrevClaims = 0;
static SDL_Rect overlays[16], prevOverlays[16];
static int nOverlays = 0, nPrevOverlays = 0;
static int layer = 0;                  /* >0 while drawing an overlay */

static TTF_Font* fonts[UI_FONT_COUNT];

/* ---------------- text cache ---------------- */
#define TEXT_CACHE 384
typedef struct {
    int font;
    Uint32 color;
    char* str;
    SDL_Texture* tex;
    int w, h;
    int lastUsed;
} CachedText;
static CachedText cache[TEXT_CACHE];

static SDL_Color toColor(Uint32 rgba) {
    SDL_Color c = {(rgba >> 24) & 255, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255};
    return c;
}

static CachedText* cachedText(int font, Uint32 color, const char* s) {
    if (s == NULL || *s == '\0' || fonts[font] == NULL)
        return NULL;
    int freeSlot = -1, oldest = 0;
    for (int i = 0; i < TEXT_CACHE; i++) {
        CachedText* c = &cache[i];
        if (c->str == NULL) {
            if (freeSlot < 0) freeSlot = i;
            continue;
        }
        if (c->font == font && c->color == color && strcmp(c->str, s) == 0) {
            c->lastUsed = ui.frame;
            return c;
        }
        if (cache[oldest].str == NULL || c->lastUsed < cache[oldest].lastUsed)
            oldest = i;
    }
    int slot = freeSlot >= 0 ? freeSlot : oldest;
    CachedText* c = &cache[slot];
    if (c->str) {
        free(c->str);
        SDL_DestroyTexture(c->tex);
        c->str = NULL;
    }
    SDL_Surface* surf = TTF_RenderUTF8_Blended(fonts[font], s, toColor(color));
    if (surf == NULL)
        return NULL;
    c->tex = SDL_CreateTextureFromSurface(uiRenderer, surf);
    c->w = surf->w;
    c->h = surf->h;
    SDL_FreeSurface(surf);
    c->str = strdup(s);
    c->font = font;
    c->color = color;
    c->lastUsed = ui.frame;
    return c;
}

/* ---------------- setup and events ---------------- */

void ui_init(SDL_Renderer* r) {
    uiRenderer = r;
    memset(&ui, 0, sizeof(ui));
    memset(&pend, 0, sizeof(pend));
    fonts[UI_FONT_SMALL] = TTF_OpenFont("data/assets/fonts/Arial.ttf", 11);
    fonts[UI_FONT_NORMAL] = TTF_OpenFont("data/assets/fonts/Arial.ttf", 13);
    fonts[UI_FONT_BIG] = TTF_OpenFont("data/assets/fonts/Arial.ttf", 18);
    fonts[UI_FONT_MONO] = TTF_OpenFont("data/assets/fonts/AndaleMono.ttf", 12);
    if (fonts[UI_FONT_BIG])
        TTF_SetFontStyle(fonts[UI_FONT_BIG], TTF_STYLE_BOLD);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_StartTextInput();
}

static int inList(SDL_Rect* list, int n, int x, int y) {
    for (int i = 0; i < n; i++) {
        if (ui_inRect(list[i], x, y))
            return 1;
    }
    return 0;
}

static int uiOwns(int x, int y) {
    return ui.modalOpen || inList(prevClaims, nPrevClaims, x, y) || inList(prevOverlays, nPrevOverlays, x, y);
}

int ui_handleEvent(SDL_Event* e) {
    switch (e->type) {
        case SDL_MOUSEMOTION:
            pend.mx = e->motion.x;
            pend.my = e->motion.y;
            if (drag.active) {                 /* touch-drag scrolling a list */
                if (abs(e->motion.y - drag.startY) > 8 || abs(e->motion.x - drag.startX) > 8)
                    drag.moved = 1;
                drag.accum += e->motion.y - drag.lastY;
                drag.lastY = e->motion.y;
                while (drag.accum >= 20) { pend.wheel++; drag.accum -= 20; }
                while (drag.accum <= -20) { pend.wheel--; drag.accum += 20; }
                return 1;
            }
            return ui.modalOpen;
        case SDL_MOUSEBUTTONDOWN:
            pend.mx = e->button.x;
            pend.my = e->button.y;
            releaseHover = 0;
            if (e->button.button == SDL_BUTTON_LEFT && ui_mobile &&
                inList(prevScrolls, nPrevScrolls, e->button.x, e->button.y)) {
                /* wait: a drag scrolls, a tap clicks when the finger lifts */
                drag.active = 1;
                drag.moved = 0;
                drag.accum = 0;
                drag.startX = e->button.x;
                drag.startY = drag.lastY = e->button.y;
                return 1;
            }
            if (e->button.button == SDL_BUTTON_LEFT) {
                pend.pressed = 1;
                pend.down = 1;
            } else if (e->button.button == SDL_BUTTON_RIGHT) {
                pend.rightPressed = 1;
                pend.rightDown = 1;
            }
            return uiOwns(e->button.x, e->button.y);
        case SDL_MOUSEBUTTONUP:
            if (ui_mobile)
                releaseHover = 2;              /* after this tap is handled */
            if (e->button.button == SDL_BUTTON_LEFT && drag.active) {
                drag.active = 0;
                if (!drag.moved) {             /* it was a tap after all */
                    pend.mx = drag.startX;
                    pend.my = drag.startY;
                    pend.pressed = 1;
                    pend.released = 1;
                }
                return 1;
            }
            if (e->button.button == SDL_BUTTON_LEFT) {
                pend.down = 0;
                pend.released = 1;
            } else if (e->button.button == SDL_BUTTON_RIGHT) {
                pend.rightDown = 0;
            }
            return ui.modalOpen;
        case SDL_MOUSEWHEEL:
            pend.wheel += e->wheel.y;
            return uiOwns(pend.mx, pend.my);
        case SDL_TEXTINPUT:
            if (ui.focus == NULL && !ui.modalOpen)
                return 0;
            if (strlen(pend.text) + strlen(e->text.text) < sizeof(pend.text))
                strcat(pend.text, e->text.text);
            return 1;
        case SDL_KEYDOWN: {
            if (ui.focus == NULL && !ui.modalOpen)
                return 0;
            SDL_Keycode k = e->key.keysym.sym;
            if (k == SDLK_RETURN || k == SDLK_KP_ENTER) pend.keyEnter = 1;
            else if (k == SDLK_BACKSPACE) pend.keyBackspace++;
            else if (k == SDLK_TAB) pend.keyTab = 1;
            else if (k == SDLK_ESCAPE) pend.keyEscape = 1;
            else if (k == SDLK_LEFT) pend.keyLeft = 1;
            else if (k == SDLK_RIGHT) pend.keyRight = 1;
            else if (k == SDLK_UP) pend.keyUp = 1;
            else if (k == SDLK_DOWN) pend.keyDown = 1;
            else if (k == SDLK_z && (e->key.keysym.mod & (KMOD_CTRL | KMOD_GUI))) pend.keyUndo = 1;
            return 1;
        }
    }
    return 0;
}

void ui_beginFrame(void) {
    int modal = ui.modalOpen;
    char* focus = ui.focus;
    int frame = ui.frame + 1;
    int down = pend.down, rdown = pend.rightDown;
    ui = pend;
    ui.modalOpen = modal;
    ui.focus = focus;
    ui.frame = frame;
    /* carry over the things that are state rather than events */
    int mx = pend.mx, my = pend.my;
    memset(&pend, 0, sizeof(pend));
    pend.mx = mx;
    pend.my = my;
    pend.down = down;
    pend.rightDown = rdown;
    nClaims = 0;
    nOverlays = 0;
    layer = 0;
    nTextRects = 0;
    nScrolls = 0;
    if (releaseHover && --releaseHover == 0 && !pend.down) {
        pend.mx = pend.my = -1000;             /* the finger lifted: stop hovering */
        if (!ui.pressed) ui.mx = ui.my = -1000;
    }
}

static char lastPublished[1024];

/* the login screen draws its own fields; it tells the page here */
void ui_publishTextRects(const char* rects) {
#ifdef __EMSCRIPTEN__
    if (strcmp(rects, lastPublished) == 0)
        return;
    snprintf(lastPublished, sizeof(lastPublished), "%s", rects);
    EM_ASM({ window.gameTextRects = UTF8ToString($0); }, rects);
#else
    (void)rects;
#endif
}

static void publishTextRects(void) {
#ifdef __EMSCRIPTEN__
    char now[1024];
    int len = 0;
    now[0] = '\0';
    for (int i = 0; i < nTextRects && len < (int)sizeof(now) - 40; i++)
        len += snprintf(now + len, sizeof(now) - len, "%d,%d,%d,%d;", textRects[i].x, textRects[i].y, textRects[i].w, textRects[i].h);
    ui_publishTextRects(now);
#endif
}

/* The page's hidden text box (the phone keyboard types into it) queues
 * what was typed; here it becomes ordinary key and text events. */
void ui_pollWebInput(void) {
#ifdef __EMSCRIPTEN__
    for (int guard = 0; guard < 64; guard++) {
        int c = EM_ASM_INT({
            var q = window.gameInputQueue;
            return (q && q.length) ? q.shift() : 0;
        });
        if (c == 0)
            break;
        SDL_Event ev;
        memset(&ev, 0, sizeof(ev));
        if (c < 0) {                       /* -13 Enter, -8 Backspace */
            ev.type = SDL_KEYDOWN;
            ev.key.keysym.sym = c == -13 ? SDLK_RETURN : SDLK_BACKSPACE;
            SDL_PushEvent(&ev);
            continue;
        }
        if (c < 32 || c > 126)
            continue;
        ev.type = SDL_KEYDOWN;             /* the login screen reads keys */
        ev.key.keysym.sym = tolower(c);
        SDL_PushEvent(&ev);
        SDL_Event t;
        memset(&t, 0, sizeof(t));
        t.type = SDL_TEXTINPUT;            /* everything else reads text */
        t.text.text[0] = (char)c;
        SDL_PushEvent(&t);
    }
#endif
}

void ui_detectMobile(void) {
#ifdef __EMSCRIPTEN__
    ui_mobile = EM_ASM_INT({ return window.gameMobile ? 1 : 0; });
#endif
}

void ui_endFrame(void) {
    publishTextRects();
    memcpy(prevScrolls, scrolls, sizeof(SDL_Rect) * nScrolls);
    nPrevScrolls = nScrolls;
    memcpy(prevClaims, claims, sizeof(SDL_Rect) * nClaims);
    nPrevClaims = nClaims;
    nPrevOverlays = 0;
    for (int i = 0; i < nOverlays; i++) {
        /* a full-window tool that closed during this frame must not keep
           swallowing clicks on the next one */
        int fullWindow = overlays[i].x == 0 && overlays[i].y == 0 && overlays[i].w >= 640 && overlays[i].h >= 576;
        if (fullWindow && !ui.modalOpen)
            continue;
        prevOverlays[nPrevOverlays++] = overlays[i];
    }
}

void ui_claim(SDL_Rect r) {
    if (layer > 0) {
        if (nOverlays < 16)
            overlays[nOverlays++] = r;
    } else if (nClaims < MAX_CLAIMS) {
        claims[nClaims++] = r;
    }
}

void ui_pushOverlay(SDL_Rect r) {
    layer++;
    ui_claim(r);
}

void ui_popOverlay(void) {
    if (layer > 0)
        layer--;
}

int ui_inRect(SDL_Rect r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/* base widgets don't react to a point covered by an overlay that was on
 * screen last frame (a dropdown list or a popup drawn on top of them) */
static int blocked(int x, int y) {
    return layer == 0 && inList(prevOverlays, nPrevOverlays, x, y);
}

int ui_hover(SDL_Rect r) {
    return ui_inRect(r, ui.mx, ui.my) && !blocked(ui.mx, ui.my);
}

int ui_clicked(SDL_Rect r) {
    if (ui.pressed && ui_inRect(r, ui.mx, ui.my) && !blocked(ui.mx, ui.my)) {
        ui.pressed = 0;
        return 1;
    }
    return 0;
}

void ui_eatClick(void) { ui.pressed = 0; }

/* ---------------- drawing ---------------- */

void ui_color(Uint32 c) {
    SDL_SetRenderDrawColor(uiRenderer, (c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255);
}

void ui_fill(SDL_Rect r, Uint32 c) {
    ui_color(c);
    SDL_RenderFillRect(uiRenderer, &r);
}

void ui_outline(SDL_Rect r, Uint32 c) {
    ui_color(c);
    SDL_RenderDrawRect(uiRenderer, &r);
}

void ui_line(int x1, int y1, int x2, int y2, Uint32 c) {
    ui_color(c);
    SDL_RenderDrawLine(uiRenderer, x1, y1, x2, y2);
}

void ui_panel(SDL_Rect r) {
    ui_fill(r, UI_BG);
    ui_outline(r, UI_BORDER);
    SDL_Rect in = {r.x + 1, r.y + 1, r.w - 2, r.h - 2};
    ui_outline(in, 0x55555588);
}

int ui_textWidth(int font, const char* s) {
    int w = 0, h = 0;
    if (s && *s && fonts[font])
        TTF_SizeUTF8(fonts[font], s, &w, &h);
    return w;
}

int ui_fontHeight(int font) {
    return fonts[font] ? TTF_FontHeight(fonts[font]) : 12;
}

void ui_text(int font, int x, int y, Uint32 c, const char* s) {
    CachedText* t = cachedText(font, c, s);
    if (t == NULL)
        return;
    SDL_Rect dst = {x, y, t->w, t->h};
    SDL_RenderCopy(uiRenderer, t->tex, NULL, &dst);
}

void ui_textf(int font, int x, int y, Uint32 c, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    ui_text(font, x, y, c, buf);
}

void ui_textCentered(int font, SDL_Rect r, Uint32 c, const char* s) {
    int w = ui_textWidth(font, s);
    int h = ui_fontHeight(font);
    ui_text(font, r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, c, s);
}

/* Breaks s into lines no wider than width. Calls emit for each line. */
static int wrapLines(int font, const char* s, int width, void (*emit)(const char*, int, void*), void* ctx) {
    char line[512];
    int lines = 0;
    const char* p = s;
    while (*p) {
        int len = 0, lastSpace = -1;
        line[0] = '\0';
        while (p[len] && p[len] != '\n' && len < (int)sizeof(line) - 1) {
            line[len] = p[len];
            line[len + 1] = '\0';
            if (ui_textWidth(font, line) > width && len > 0) {
                line[len] = '\0';
                break;
            }
            if (p[len] == ' ')
                lastSpace = len;
            len++;
        }
        int take = len;
        if (p[len] && p[len] != '\n' && lastSpace > 0)
            take = lastSpace + 1;       /* break after the last whole word */
        line[take] = '\0';
        emit(line, lines++, ctx);
        p += take;
        if (*p == '\n')
            p++;
        if (take == 0)
            break;
    }
    return lines;
}

typedef struct { int font, x, y; Uint32 c; } WrapCtx;
static void drawLine(const char* s, int i, void* v) {
    WrapCtx* w = v;
    ui_text(w->font, w->x, w->y + i * (ui_fontHeight(w->font) + 1), w->c, s);
}

int ui_textWrapped(int font, int x, int y, int width, Uint32 c, const char* s) {
    WrapCtx w = {font, x, y, c};
    int n = wrapLines(font, s, width, drawLine, &w);
    return n * (ui_fontHeight(font) + 1);
}

/* ---------------- widgets ---------------- */

int ui_buttonEx(SDL_Rect r, const char* label, int enabled, int active) {
    ui_claim(r);
    int hover = enabled && ui_hover(r);
    Uint32 bg = !enabled ? 0x2a2a2aff : active ? UI_BUTTON_ON : hover ? UI_BUTTON_HI : UI_BUTTON;
    ui_fill(r, bg);
    ui_outline(r, active ? UI_YELLOW : hover ? 0xbbbbbbff : 0x777777ff);
    ui_textCentered(UI_FONT_NORMAL, r, enabled ? UI_YELLOW : 0x777777ff, label);
    return enabled && ui_clicked(r);
}

int ui_button(SDL_Rect r, const char* label) {
    return ui_buttonEx(r, label, 1, 0);
}

int ui_checkbox(SDL_Rect r, const char* label, int* value) {
    ui_claim(r);
    SDL_Rect box = {r.x, r.y + (r.h - 14) / 2, 14, 14};
    ui_fill(box, UI_FIELD);
    ui_outline(box, ui_hover(r) ? UI_YELLOW : 0xaaaaaaff);
    if (*value) {
        SDL_Rect tick = {box.x + 3, box.y + 3, 8, 8};
        ui_fill(tick, UI_GREEN);
    }
    ui_text(UI_FONT_NORMAL, r.x + 20, r.y + (r.h - ui_fontHeight(UI_FONT_NORMAL)) / 2, UI_TEXT, label);
    if (ui_clicked(r)) {
        *value = !*value;
        return 1;
    }
    return 0;
}

static int allowedChar(int filter, unsigned char c) {
    if (c < 32 || c > 126)
        return 0;
    switch (filter) {
        case UI_FILTER_NAME:
            return isalnum(c) || c == ' ' || c == '-' || c == '\'' || c == '.' || c == '!' || c == '?';
        case UI_FILTER_DIGITS:
            return isdigit(c);
        case UI_FILTER_FREE:
            return strchr(";+|^~\\", c) == NULL;
        case UI_FILTER_PASSWORD:
            return islower(c) || isdigit(c);
        case UI_FILTER_USERNAME:
            return islower(c) || isdigit(c) || c == '_';
        default:
            return c != ';';                 /* ";+;" separates message fields */
    }
}

void ui_focus(char* buf) { ui.focus = buf; }

/* Applies this frame's typing to a focused buffer. Returns 1 on Enter. */
static int editBuffer(char* buf, int cap, int filter) {
    int len = (int)strlen(buf);
    for (const char* t = ui.text; *t; t++) {
        if (allowedChar(filter, (unsigned char)*t) && len < cap - 1) {
            buf[len++] = *t;
            buf[len] = '\0';
        }
    }
    ui.text[0] = '\0';
    while (ui.keyBackspace > 0 && len > 0) {
        buf[--len] = '\0';
        ui.keyBackspace--;
    }
    ui.keyBackspace = 0;
    if (ui.keyEnter) {
        ui.keyEnter = 0;
        return 1;
    }
    return 0;
}

static void caret(int x, int y, int h) {
    if ((SDL_GetTicks() / 500) % 2 == 0)
        ui_fill((SDL_Rect){x, y, 1, h}, UI_TEXT);
}

int ui_textField(SDL_Rect r, char* buf, int cap, int filter, const char* placeholder) {
    ui_claim(r);
    ui_textRect(r);
    int focused = ui.focus == buf;
    if (ui_clicked(r)) {
        ui.focus = buf;
        focused = 1;
    } else if (focused && ui.pressed && !ui_inRect(r, ui.mx, ui.my)) {
        ui.focus = NULL;                 /* clicked somewhere else */
        focused = 0;
    }
    ui_fill(r, UI_FIELD);
    ui_outline(r, focused ? UI_YELLOW : ui_hover(r) ? 0xbbbbbbff : 0x777777ff);
    int entered = focused ? editBuffer(buf, cap, filter) : 0;
    int fh = ui_fontHeight(UI_FONT_NORMAL);
    int ty = r.y + (r.h - fh) / 2;
    SDL_Rect clip = {r.x + 4, r.y, r.w - 8, r.h};
    SDL_RenderSetClipRect(uiRenderer, &clip);
    char stars[64];
    const char* shown = buf;
    if (filter == UI_FILTER_PASSWORD) {
        size_t n = strlen(buf) < sizeof(stars) - 1 ? strlen(buf) : sizeof(stars) - 1;
        memset(stars, '*', n);
        stars[n] = '\0';
        shown = stars;
    }
    int w = ui_textWidth(UI_FONT_NORMAL, shown);
    int x = r.x + 5;
    if (w > r.w - 12)
        x -= w - (r.w - 12);             /* keep the end visible */
    if (*buf)
        ui_text(UI_FONT_NORMAL, x, ty, UI_TEXT, shown);
    else if (placeholder && !focused)
        ui_text(UI_FONT_NORMAL, x, ty, 0x6f6f6fff, placeholder);
    if (focused)
        caret(x + w + 1, ty + 1, fh - 2);
    SDL_RenderSetClipRect(uiRenderer, NULL);
    return entered;
}

typedef struct { int x, y, font, lastW, lines; } AreaCtx;
static void areaLine(const char* s, int i, void* v) {
    AreaCtx* a = v;
    ui_text(a->font, a->x, a->y + i * (ui_fontHeight(a->font) + 1), UI_TEXT, s);
    a->lastW = ui_textWidth(a->font, s);
    a->lines = i + 1;
}

int ui_textArea(SDL_Rect r, char* buf, int cap, int filter, const char* placeholder) {
    ui_claim(r);
    int focused = ui.focus == buf;
    if (ui_clicked(r)) {
        ui.focus = buf;
        focused = 1;
    } else if (focused && ui.pressed && !ui_inRect(r, ui.mx, ui.my)) {
        ui.focus = NULL;
        focused = 0;
    }
    ui_fill(r, UI_FIELD);
    ui_outline(r, focused ? UI_YELLOW : ui_hover(r) ? 0xbbbbbbff : 0x777777ff);
    int entered = focused ? editBuffer(buf, cap, filter) : 0;
    AreaCtx a = {r.x + 5, r.y + 4, UI_FONT_NORMAL, 0, 0};
    if (*buf)
        wrapLines(UI_FONT_NORMAL, buf, r.w - 12, areaLine, &a);
    else if (placeholder && !focused)
        ui_textWrapped(UI_FONT_NORMAL, r.x + 5, r.y + 4, r.w - 12, 0x6f6f6fff, placeholder);
    if (focused) {
        int fh = ui_fontHeight(UI_FONT_NORMAL);
        int line = a.lines > 0 ? a.lines - 1 : 0;
        caret(r.x + 5 + a.lastW + 1, r.y + 4 + line * (fh + 1) + 1, fh - 2);
    }
    char count[16];
    snprintf(count, sizeof(count), "%d/%d", (int)strlen(buf), cap - 1);
    ui_text(UI_FONT_SMALL, r.x + r.w - 6 - ui_textWidth(UI_FONT_SMALL, count), r.y + r.h - 15, 0x777777ff, count);
    return entered;
}

/* ---------------- drop-down list ---------------- */

static int containsNoCase(const char* hay, const char* needle) {
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        if (strncasecmp(hay, needle, n) == 0)
            return 1;
    }
    return n == 0;
}

static void triangle(int x, int y, Uint32 c) {
    for (int i = 0; i < 5; i++)
        ui_line(x + i, y + i, x + 8 - i, y + i, c);
}

void ui_dropListClose(UIDropList* d) {
    d->open = 0;
    d->filter[0] = '\0';
    if (ui.focus == d->filter)
        ui.focus = d->prevFocus;
    d->prevFocus = NULL;
}

int ui_dropList(UIDropList* d, SDL_Rect anchor, SDL_Rect popup, int count, UIListGetter get,
                void* ctx, int selected, const char* emptyLabel) {
    int picked = -1;
    /* the closed button */
    ui_claim(anchor);
    int hover = ui_hover(anchor);
    ui_fill(anchor, d->open ? UI_BUTTON_HI : hover ? UI_BUTTON_HI : UI_BUTTON);
    ui_outline(anchor, d->open ? UI_YELLOW : 0x999999ff);
    UIListItem cur = {0};
    if (selected >= 0 && selected < count)
        get(selected, &cur, ctx);
    int textX = anchor.x + 6;
    if (cur.icon) {
        int s = anchor.h - 6;
        SDL_Rect ic = {anchor.x + 3, anchor.y + 3, s, s};
        SDL_RenderCopy(uiRenderer, cur.icon, NULL, &ic);
        textX = ic.x + s + 6;
    }
    SDL_Rect clipA = {textX, anchor.y, anchor.w - (textX - anchor.x) - 16, anchor.h};
    SDL_RenderSetClipRect(uiRenderer, &clipA);
    ui_text(UI_FONT_NORMAL, textX, anchor.y + (anchor.h - ui_fontHeight(UI_FONT_NORMAL)) / 2,
            cur.label ? UI_TEXT : UI_DIM, cur.label ? cur.label : emptyLabel);
    SDL_RenderSetClipRect(uiRenderer, NULL);
    triangle(anchor.x + anchor.w - 14, anchor.y + anchor.h / 2 - 2, UI_YELLOW);
    if (ui_clicked(anchor)) {
        if (d->open) {
            ui_dropListClose(d);
        } else {
            d->open = 1;
            d->filter[0] = '\0';
            d->prevFocus = ui.focus;
            ui.focus = d->filter;       /* typing filters the list */
            /* scroll so the current choice is visible */
            int rows = (popup.h - 30) / 26;
            d->scroll = selected > rows / 2 ? selected - rows / 2 : 0;
        }
        return -1;
    }
    if (!d->open)
        return -1;

    /* the open list, on top of everything drawn before it */
    ui_pushOverlay(popup);
    ui_panel(popup);
    SDL_Rect filterRect = {popup.x + 4, popup.y + 4, popup.w - 8, 22};
    ui_textRect(filterRect);
    ui_scrollRegion((SDL_Rect){popup.x, popup.y + 30, popup.w, popup.h - 30});
    ui_fill(filterRect, UI_FIELD);
    ui_outline(filterRect, 0x777777ff);
    int enter = ui.keyEnter;              /* Enter picks the top match */
    if (ui.focus == d->filter)
        editBuffer(d->filter, sizeof(d->filter), UI_FILTER_NAME);
    if (d->filter[0])
        ui_textf(UI_FONT_NORMAL, filterRect.x + 5, filterRect.y + 4, UI_TEXT, "%s", d->filter);
    else
        ui_text(UI_FONT_NORMAL, filterRect.x + 5, filterRect.y + 4, 0x6f6f6fff, "Type to search...");

    int idx[4096];
    int n = 0;
    for (int i = 0; i < count && n < 4096; i++) {
        UIListItem it = {0};
        get(i, &it, ctx);
        if (d->filter[0] == '\0' || (it.label && containsNoCase(it.label, d->filter)))
            idx[n++] = i;
    }
    int rowH = 26;
    SDL_Rect listRect = {popup.x + 2, popup.y + 30, popup.w - 4, popup.h - 32};
    int rows = listRect.h / rowH;
    if (ui_inRect(popup, ui.mx, ui.my) && ui.wheel) {
        d->scroll -= ui.wheel * 2;
        ui.wheel = 0;
    }
    if (ui.keyDown) d->scroll++;
    if (ui.keyUp) d->scroll--;
    if (d->scroll > n - rows) d->scroll = n - rows;
    if (d->scroll < 0) d->scroll = 0;

    SDL_RenderSetClipRect(uiRenderer, &listRect);
    for (int r = 0; r < rows && d->scroll + r < n; r++) {
        int i = idx[d->scroll + r];
        UIListItem it = {0};
        get(i, &it, ctx);
        SDL_Rect row = {listRect.x, listRect.y + r * rowH, listRect.w - 8, rowH};
        int h = ui_hover(row);
        if (i == selected)
            ui_fill(row, 0x3d3415ff);
        else if (h)
            ui_fill(row, UI_BUTTON_HI);
        int x = row.x + 4;
        if (it.icon) {
            SDL_Rect ic = {x, row.y + 2, 22, 22};
            SDL_RenderCopy(uiRenderer, it.icon, NULL, &ic);
            ui_outline(ic, 0x00000088);
            x += 28;
        }
        ui_text(UI_FONT_NORMAL, x, row.y + 6, i == selected ? UI_YELLOW : UI_TEXT, it.label ? it.label : "?");
        if (it.detail)
            ui_text(UI_FONT_SMALL, row.x + row.w - 4 - ui_textWidth(UI_FONT_SMALL, it.detail), row.y + 8, UI_DIM, it.detail);
        if (ui_clicked(row))
            picked = i;
    }
    SDL_RenderSetClipRect(uiRenderer, NULL);
    if (n == 0)
        ui_text(UI_FONT_NORMAL, listRect.x + 8, listRect.y + 6, UI_DIM, "Nothing matches.");
    /* scrollbar */
    if (n > rows) {
        SDL_Rect track = {listRect.x + listRect.w - 6, listRect.y, 5, rows * rowH};
        ui_fill(track, 0x333333ff);
        int th = track.h * rows / n;
        if (th < 12) th = 12;
        int ty = track.y + (track.h - th) * d->scroll / (n - rows);
        ui_fill((SDL_Rect){track.x, ty, track.w, th}, 0x999999ff);
    }
    if (enter && n > 0) {
        picked = idx[d->scroll];
        ui.keyEnter = 0;
    }
    ui_popOverlay();

    if (picked >= 0 || ui.keyEscape) {
        ui.keyEscape = 0;
        ui_dropListClose(d);
    } else if (ui.pressed && !ui_inRect(popup, ui.mx, ui.my) && !ui_inRect(anchor, ui.mx, ui.my)) {
        ui_dropListClose(d);             /* clicked elsewhere */
    }
    return picked;
}

/* ---------------- toast ---------------- */

static char toastMsg[256];
static int toastOk;
static Uint32 toastAt;

void ui_toast(int ok, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(toastMsg, sizeof(toastMsg), fmt, ap);
    va_end(ap);
    toastOk = ok;
    toastAt = SDL_GetTicks();
}

void ui_renderToast(SDL_Rect area) {
    if (!toastMsg[0] || ui.modalOpen)
        return;                          /* full-window tools show their own messages */
    Uint32 age = SDL_GetTicks() - toastAt;
    Uint32 life = 3500 + 40 * (Uint32)strlen(toastMsg);
    if (age > life) {
        toastMsg[0] = '\0';
        return;
    }
    int w = ui_textWidth(UI_FONT_NORMAL, toastMsg);
    int maxW = area.w - 24;
    int lines = 1;
    if (w > maxW) {
        lines = (w + maxW - 1) / maxW + 1;
        w = maxW;
    }
    int h = lines * (ui_fontHeight(UI_FONT_NORMAL) + 1) + 10;
    SDL_Rect box = {area.x + (area.w - w) / 2 - 8, area.y + area.h - h - 10, w + 16, h};
    Uint8 alpha = age > life - 400 ? (Uint8)(230 * (life - age) / 400) : 230;
    ui_fill(box, (0x101010u << 8) | alpha);
    ui_outline(box, ((toastOk ? 0x6ee36eu : 0xff6b6bu) << 8) | alpha);
    ui_textWrapped(UI_FONT_NORMAL, box.x + 8, box.y + 5, w + 2, ((toastOk ? 0xc8ffc8u : 0xffd0d0u) << 8) | alpha, toastMsg);
}

SDL_Texture* ui_loadTexture(const char* path) {
    SDL_Surface* s = IMG_Load(path);
    if (s == NULL)
        return NULL;
    SDL_Texture* t = SDL_CreateTextureFromSurface(uiRenderer, s);
    SDL_FreeSurface(s);
    return t;
}
