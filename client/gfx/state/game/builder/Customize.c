#include "Builder.h"
#include "../../../GUI.h"
#include "../../../ui/UI.h"
#include "../../../ui/Art.h"
#include "../../../ui/Avatar.h"
#include "../../../ui/Library.h"
#include "../../../../net/communication/BuilderNet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The character creator: shown on your first login (and from the wrench
 * tab later). */

static struct {
    int open, required;
    Look look;
    int colorOf;               /* 0 hair, 1 shirt, 2 legs, 3 shoes */
} C;

int customize_isOpen(void) { return C.open; }

void customize_open(int required) {
    if (C.open)
        return;
    memset(&C, 0, sizeof(C));
    if (!look_parse(players_myLook(), &C.look))
        look_parse(DEFAULT_LOOK, &C.look);
    if (required && strcmp(players_myLook(), DEFAULT_LOOK) == 0) {
        C.look.hair = 1;                   /* start from something with hair */
        C.look.hairColor = 20;
    }
    C.open = 1;
    C.required = required;
}

static int* colorSlot(void) {
    switch (C.colorOf) {
        case 0: return &C.look.hairColor;
        case 1: return &C.look.shirtColor;
        case 2: return &C.look.legsColor;
        default: return &C.look.shoesColor;
    }
}

static void randomize(void) {
    C.look.gender = rand() % 2;
    C.look.hair = rand() % avatar_numHair();
    C.look.shirt = rand() % avatar_numShirts();
    C.look.legs = rand() % avatar_numLegs();
    C.look.skin = rand() % avatar_numSkins();
    C.look.hairColor = 1 + rand() % 63;
    C.look.shirtColor = 1 + rand() % 63;
    C.look.legsColor = 1 + rand() % 63;
    C.look.shoesColor = 1 + rand() % 63;
}

/* "<  name  >" picker; returns the new index */
static int picker(int x, int y, const char* label, int value, int count, const char* (*name)(int)) {
    ui_text(UI_FONT_NORMAL, x, y + 5, UI_TEXT, label);
    SDL_Rect l = {x + 80, y, 30, 26}, r = {x + 300, y, 30, 26};
    SDL_Rect mid = {x + 114, y, 182, 26};
    if (ui_button(l, "<")) value = (value + count - 1) % count;
    if (ui_button(r, ">")) value = (value + 1) % count;
    ui_fill(mid, UI_FIELD);
    ui_outline(mid, 0x777777ff);
    ui_textCentered(UI_FONT_NORMAL, mid, UI_YELLOW, name(value));
    return value;
}

void customize_render(void) {
    SDL_Rect win = {0, 0, 640, 576};
    ui_pushOverlay(win);
    ui_fill(win, 0x111111f8);
    ui_outline(win, UI_BORDER);
    ui_text(UI_FONT_BIG, 16, 10, UI_YELLOW, C.required ? "Create your character" : "Change your appearance");
    ui_text(UI_FONT_SMALL, 16, 34, UI_DIM, C.required ? "Welcome! Pick how you look. Everyone in the game will see you like this."
                                                      : "Everyone in the game will see the change right away.");
    char code[LOOK_LEN + 1];
    look_encode(&C.look, code);
    SDL_Texture* me = avatar_texture(code);

    /* previews */
    SDL_Rect big = {24, 60, 192, 192};
    SDL_RenderCopy(uiRenderer, tiles_texture(10), NULL, &big);
    SDL_RenderCopy(uiRenderer, me, NULL, &big);
    ui_outline(big, UI_BORDER);
    for (int i = 0; i < 9; i++) {
        SDL_Rect t = {24 + (i % 3) * 32, 270 + (i / 3) * 32, 32, 32};
        SDL_RenderCopy(uiRenderer, tiles_texture(i == 4 ? 1 : 10), NULL, &t);
        if (i == 4)
            SDL_RenderCopy(uiRenderer, me, NULL, &t);
    }
    SDL_Rect two = {136, 286, 64, 64};
    SDL_RenderCopy(uiRenderer, tiles_texture(10), NULL, &two);
    SDL_RenderCopy(uiRenderer, me, NULL, &two);
    ui_text(UI_FONT_SMALL, 24, 372, UI_DIM, "in game");
    ui_text(UI_FONT_SMALL, 136, 372, UI_DIM, "2x");

    int x = 250, y = 60;
    ui_text(UI_FONT_NORMAL, x, y + 5, UI_TEXT, "Body");
    if (ui_buttonEx((SDL_Rect){x + 80, y, 120, 26}, "Male", 1, C.look.gender == 0)) C.look.gender = 0;
    if (ui_buttonEx((SDL_Rect){x + 210, y, 120, 26}, "Female", 1, C.look.gender == 1)) C.look.gender = 1;
    y += 38;
    ui_text(UI_FONT_NORMAL, x, y + 5, UI_TEXT, "Skin");
    for (int i = 0; i < avatar_numSkins(); i++) {
        SDL_Rect sw = {x + 80 + i * 42, y, 36, 26};
        ui_claim(sw);
        ui_fill(sw, (avatar_skinColor(i) << 8) | 0xff);
        ui_outline(sw, 0x000000ff);
        if (i == C.look.skin) {
            ui_outline((SDL_Rect){sw.x - 2, sw.y - 2, sw.w + 4, sw.h + 4}, 0xffffffff);
            ui_outline((SDL_Rect){sw.x - 3, sw.y - 3, sw.w + 6, sw.h + 6}, 0xffffffff);
        }
        if (ui_clicked(sw)) C.look.skin = i;
    }
    y += 38;
    C.look.hair = picker(x, y, "Hair", C.look.hair, avatar_numHair(), avatar_hairName);
    y += 36;
    C.look.shirt = picker(x, y, "Shirt", C.look.shirt, avatar_numShirts(), avatar_shirtName);
    y += 36;
    C.look.legs = picker(x, y, "Legs", C.look.legs, avatar_numLegs(), avatar_legsName);
    y += 46;

    ui_text(UI_FONT_NORMAL, x, y + 5, UI_TEXT, "Colour of");
    const char* parts[4] = {"Hair", "Shirt", "Legs", "Shoes"};
    for (int i = 0; i < 4; i++) {
        if (ui_buttonEx((SDL_Rect){x + 80 + i * 64, y, 60, 26}, parts[i], 1, C.colorOf == i))
            C.colorOf = i;
    }
    y += 34;
    int* slot = colorSlot();
    for (int i = 1; i < ART_COLORS; i++) {
        int k = i - 1;
        SDL_Rect sw = {x + (k % 16) * 22, y + (k / 16) * 22, 20, 20};
        ui_claim(sw);
        ui_fill(sw, (artPalette[i] << 8) | 0xff);
        if (i == *slot) {
            ui_outline((SDL_Rect){sw.x - 1, sw.y - 1, sw.w + 2, sw.h + 2}, 0xffffffff);
            ui_outline((SDL_Rect){sw.x - 2, sw.y - 2, sw.w + 4, sw.h + 4}, 0xffffffff);
            ui_outline(sw, 0x000000ff);
        }
        if (ui_clicked(sw)) *slot = i;
    }
    y += 4 * 22 + 14;
    if (ui_button((SDL_Rect){x, y, 120, 28}, "Randomize"))
        randomize();

    if (!C.required && (ui_button((SDL_Rect){430, 532, 90, 30}, "Cancel") || ui.keyEscape))
        C.open = 0;
    if (ui_buttonEx((SDL_Rect){528, 532, 96, 30}, C.required ? "Play!" : "Save", 1, 1)) {
        look_encode(&C.look, code);
        net_setLook(code);
        players_setMyLook(code);           /* show it right away */
        C.open = 0;
    }
    ui_eatClick();
    ui_popOverlay();
}
