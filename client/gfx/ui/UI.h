#ifndef H_UI
#define H_UI
/* A small immediate-mode UI toolkit for the builder tools (map editor,
 * pixel art editor, dialogue editor, world map).
 *
 * Each frame: ui_beginFrame(), then draw widgets; a widget function both
 * draws itself and reports whether it was clicked this frame. Events from
 * SDL go through ui_handleEvent(), which also says whether the old game
 * code should still see the event (it shouldn't when it landed on a UI
 * widget or a modal window is open). */
#include "SDL2/SDL.h"
#include "SDL2/SDL_ttf.h"

/* colours, matching the game's dark panels and yellow button text */
#define UI_BG        0x1b1b1bff
#define UI_PANEL     0x262626ff
#define UI_BORDER    0xd8d8d8ff
#define UI_BUTTON    0x333333ff
#define UI_BUTTON_HI 0x474747ff
#define UI_BUTTON_ON 0x5a4a10ff
#define UI_TEXT      0xffffffff
#define UI_DIM       0x9a9a9aff
#define UI_YELLOW    0xffe14aff
#define UI_GREEN     0x6ee36eff
#define UI_RED       0xff6b6bff
#define UI_CYAN      0x00ffffff
#define UI_FIELD     0x0e0e0eff

enum { UI_FONT_SMALL = 0, UI_FONT_NORMAL = 1, UI_FONT_BIG = 2, UI_FONT_MONO = 3, UI_FONT_COUNT };

/* text filters for ui_textField */
enum { UI_FILTER_ANY = 0, UI_FILTER_NAME = 1, UI_FILTER_DIGITS = 2, UI_FILTER_FREE = 3,
       UI_FILTER_PASSWORD = 4 /* lowercase letters and digits, shown as stars */,
       UI_FILTER_USERNAME = 5 /* lowercase letters, digits and _ */ };

typedef struct {
    int mx, my;            /* mouse position */
    int down;              /* left button held */
    int pressed;           /* left button went down this frame */
    int released;
    int rightPressed;
    int rightDown;
    int wheel;             /* +up / -down this frame */
    int keyEnter, keyBackspace, keyTab, keyEscape, keyUndo;
    int keyLeft, keyRight, keyUp, keyDown;
    char text[64];         /* typed text this frame */
    int modalOpen;         /* a full window tool is open: game input is blocked */
    char* focus;           /* buffer of the focused text field */
    int frame;
} UIState;

extern UIState ui;
extern SDL_Renderer* uiRenderer;

void ui_init(SDL_Renderer* r);
int ui_handleEvent(SDL_Event* e);      /* 1 = consumed, don't pass to game code */
void ui_beginFrame(void);
void ui_endFrame(void);

/* declare that a screen area belongs to the UI this frame (clicks on it are
 * not passed to the game) */
void ui_claim(SDL_Rect r);
/* overlays (popups, modal windows) are drawn on top of everything else and
 * take clicks away from the widgets underneath them */
void ui_pushOverlay(SDL_Rect r);
void ui_popOverlay(void);
int ui_inRect(SDL_Rect r, int x, int y);
int ui_hover(SDL_Rect r);
int ui_clicked(SDL_Rect r);            /* pressed inside r this frame (consumes it) */
void ui_eatClick(void);

void ui_color(Uint32 rgba);
void ui_fill(SDL_Rect r, Uint32 rgba);
void ui_outline(SDL_Rect r, Uint32 rgba);
void ui_panel(SDL_Rect r);             /* dark box with a light border */
void ui_line(int x1, int y1, int x2, int y2, Uint32 rgba);

int ui_textWidth(int font, const char* s);
int ui_fontHeight(int font);
void ui_text(int font, int x, int y, Uint32 rgba, const char* s);
void ui_textCentered(int font, SDL_Rect r, Uint32 rgba, const char* s);
/* word-wrapped text; returns the height used */
int ui_textWrapped(int font, int x, int y, int width, Uint32 rgba, const char* s);
void ui_textf(int font, int x, int y, Uint32 rgba, const char* fmt, ...);

int ui_button(SDL_Rect r, const char* label);
int ui_buttonEx(SDL_Rect r, const char* label, int enabled, int active);
int ui_checkbox(SDL_Rect r, const char* label, int* value);
/* single-line text field; returns 1 when Enter is pressed in it */
int ui_textField(SDL_Rect r, char* buf, int cap, int filter, const char* placeholder);
/* multi-line (wrapping) text field */
int ui_textArea(SDL_Rect r, char* buf, int cap, int filter, const char* placeholder);
void ui_focus(char* buf);

/* A scrolling list that pops up from a button: the tile and NPC pickers. */
typedef struct {
    int open;
    int scroll;
    char filter[24];
    char* prevFocus;       /* text field to give focus back to on close */
} UIDropList;

typedef struct {
    const char* label;
    const char* detail;    /* small grey text on the right (may be NULL) */
    SDL_Texture* icon;     /* may be NULL */
} UIListItem;

typedef void (*UIListGetter)(int index, UIListItem* out, void* ctx);

/* Draws the closed dropdown button in anchor; when open, draws the list in
 * popup. Returns the index picked this frame, or -1. Typing while it is
 * open filters by label. */
int ui_dropList(UIDropList* d, SDL_Rect anchor, SDL_Rect popup, int count, UIListGetter get,
                void* ctx, int selected, const char* emptyLabel);
void ui_dropListClose(UIDropList* d);

/* a short message shown over the map for a few seconds */
void ui_toast(int ok, const char* fmt, ...);
void ui_renderToast(SDL_Rect area);

SDL_Texture* ui_loadTexture(const char* path);

/* phones and tablets */
extern int ui_mobile;
void ui_textRect(SDL_Rect r);          /* a tap here should open the on-screen keyboard */
void ui_scrollRegion(SDL_Rect r);      /* dragging here scrolls (touch) */
void ui_publishTextRects(const char* rects);   /* "x,y,w,h;..." (login screen) */
void ui_pollWebInput(void);            /* typing from the phone keyboard */
void ui_detectMobile(void);
#endif
