#include <stdlib.h>
#include "LoginState.h"
#include "SDL2/SDL.h"
#include "SDL2/SDL_image.h"
#include "SDL2/SDL_ttf.h"
#include "../../text/KeyboardHandler.h"
#include "../../text/KeyboardConstants.h"
#include "../../component/button.h"
#include "../../GUI.h"
#include "../../ui/UI.h"
#include "../../../net/client.h"
#include "../../../net/communication/Codes.h"
#include <string.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "../../../net/communication/SendMessage.h"

LoginState* newLoginState() {
    return (LoginState*) malloc(sizeof(LoginState));
}

void initLoginState(LoginState* state, SDL_Renderer* renderer) {
    TTF_Font* font = TTF_OpenFont("data/assets/fonts/Arial.ttf",16);
    state->usernameText = newTextInputField();
    state->passwordText = newTextInputField();
    state->activeField = malloc(sizeof(int));
    initTextInputField(state->usernameText,12);
    initTextInputField(state->passwordText,20);
    *(state->activeField) = 0;

    state->userWidth = malloc(sizeof(int));
    state->userHeight = malloc(sizeof(int));
    state->passWidth = malloc(sizeof(int));
    state->passHeight = malloc(sizeof(int));
    *(state->userWidth) = 12;
    *(state->userHeight) = 16;
    *(state->passWidth) = 12;
    *(state->passHeight) = 16;

    state->infoText = "Please enter your username and password.";

    state->stateRenderer = renderer;
    state->substate = malloc(sizeof(int));
    *state->substate = 0;

    SDL_Color White = {255,255,255};
    SDL_Surface* usernameSurface = TTF_RenderText_Solid(font,state->usernameText->build,White);
    state->usernameTexture = SDL_CreateTextureFromSurface(state->stateRenderer,usernameSurface);
    SDL_FreeSurface(usernameSurface);

    SDL_Surface* passwordSurface = TTF_RenderText_Solid(font,state->passwordText->build,White);
    state->passwordTexture = SDL_CreateTextureFromSurface(state->stateRenderer,passwordSurface);
    SDL_FreeSurface(passwordSurface);

    state->buttons[0] = newButton();
    state->buttons[1] = newButton();
    initButton(state->buttons[0],0,375,375);
    initButton(state->buttons[1],1,200,375);

}

void deleteLoginState(LoginState* state) {
    deleteTextInputField(state->usernameText);
    deleteTextInputField(state->passwordText);
    SDL_DestroyTexture(state->usernameTexture);
    SDL_DestroyTexture(state->passwordTexture);
    //free(state->usernameText);
    //free(state->passwordText);
    free(state->activeField);
    free(state->userWidth);
    free(state->userHeight);
    free(state->passWidth);
    free(state->passHeight);
    deleteButton(state->buttons[0]);
    deleteButton(state->buttons[1]);
    //free(state->buttons[0]);
    //free(state->buttons[1]);
    //free(state->infoText);
    //free(state->usernameRect);
    //free(state->passwordRect);
    //free(state);
}

void renderLoginState(LoginState* state, TTF_Font* font, SDL_Color color, int textUpdateRequired) {
    //render login text
    SDL_Color White = {255,255,255};
    SDL_Color Cyan = {0,255,255};
    //TTF_Font* Arial = TTF_OpenFont("gfx/assets/fonts/Arial.ttf",16);
    SDL_Rect usernameRect = {190,250,*(state->userWidth),*(state->userHeight)};
    SDL_Rect passwordRect = {190,325,*(state->passWidth),*(state->passHeight)};
    SDL_Rect infoRect0 = {180,220,100,50};
    SDL_Rect infoRect = {250,220,100,50};

    static SDL_Texture* Background_Tx = NULL; //loaded once, not every frame
    if (Background_Tx == NULL) {
        SDL_Surface* Loading_Surf = IMG_Load("data/assets/background.png");
        Background_Tx = SDL_CreateTextureFromSurface(state->stateRenderer, Loading_Surf);
        SDL_FreeSurface(Loading_Surf);
    }
    SDL_RenderCopy(state->stateRenderer,Background_Tx,NULL,NULL);
    //SDL_Surface* loginTextSurface = TTF_RenderText_Solid(Arial,state->usernameText->build,White);
    if (strlen(state->infoText)>=40) {
        TTF_SizeText(font,state->infoText,&infoRect0.w,&infoRect0.h);
        SDL_Surface* infoSurface = TTF_RenderText_Solid(font,state->infoText,Cyan);
        SDL_Texture* infoTexture = SDL_CreateTextureFromSurface(state->stateRenderer,infoSurface);
        SDL_FreeSurface(infoSurface);
        SDL_RenderCopy(state->stateRenderer,infoTexture,NULL,&infoRect0);
        SDL_DestroyTexture(infoTexture);
    }
    else if (strlen(state->infoText)>0) {
        TTF_SizeText(font,state->infoText,&infoRect.w,&infoRect.h);
        SDL_Surface* infoSurface = TTF_RenderText_Solid(font,state->infoText,Cyan);
        SDL_Texture* infoTexture = SDL_CreateTextureFromSurface(state->stateRenderer,infoSurface);
        SDL_FreeSurface(infoSurface);
        SDL_RenderCopy(state->stateRenderer,infoTexture,NULL,&infoRect);
        SDL_DestroyTexture(infoTexture);
    }
    if (textUpdateRequired == 1) {
        //redraw the typed username and the password as stars
        if (state->usernameTexture) SDL_DestroyTexture(state->usernameTexture);
        if (state->passwordTexture) SDL_DestroyTexture(state->passwordTexture);
        state->usernameTexture = NULL;
        state->passwordTexture = NULL;
        *(state->userWidth) = *(state->userHeight) = 0;
        *(state->passWidth) = *(state->passHeight) = 0;
        if (state->usernameText->build[0]) {
            SDL_Surface* userSurface = TTF_RenderText_Solid(font,state->usernameText->build,White);
            state->usernameTexture = SDL_CreateTextureFromSurface(state->stateRenderer,userSurface);
            TTF_SizeText(font,state->usernameText->build,(state->userWidth),(state->userHeight));
            SDL_FreeSurface(userSurface);
        }
        size_t plen = strlen(state->passwordText->build);
        if (plen > 0) {
            char pwdHidden[64];
            if (plen > sizeof(pwdHidden)-1) plen = sizeof(pwdHidden)-1;
            memset(pwdHidden,'*',plen);
            pwdHidden[plen] = '\0';
            SDL_Surface* passwordSurface = TTF_RenderText_Solid(font,pwdHidden,White);
            state->passwordTexture = SDL_CreateTextureFromSurface(state->stateRenderer,passwordSurface);
            TTF_SizeText(font,pwdHidden,state->passWidth,state->passHeight);
            SDL_FreeSurface(passwordSurface);
        }
    }
    renderButton_old(state->buttons[0],state->stateRenderer);
    renderButton_old(state->buttons[1],state->stateRenderer);

    SDL_RenderCopy(state->stateRenderer, state->usernameTexture, NULL, &usernameRect);
    SDL_RenderCopy(state->stateRenderer, state->passwordTexture, NULL, &passwordRect);

    //on a phone, tapping a field opens the keyboard
    ui_publishTextRects("110,236,440,50;110,308,440,50;");

    //a blinking cursor shows which field you're typing in
    if (*(state->substate) == 0 && (SDL_GetTicks() / 500) % 2 == 0) {
        int field = *(state->activeField);
        SDL_Rect caret = {field == 0 ? 192 + *(state->userWidth) : 192 + *(state->passWidth),
                          field == 0 ? 252 : 327, 2, 18};
        SDL_SetRenderDrawColor(state->stateRenderer, 255, 230, 0, 255);
        SDL_RenderFillRect(state->stateRenderer, &caret);
    }

    //how to log in, under the box (drawn once, then reused)
    static SDL_Texture* help[4];
    static int helpW[4], helpH[4];
    static const char* helpText[4] = {
        "Type your username, then press Tab or Enter.",
        "Type your password, then press Enter to log in.",
        "New here? A new username makes a new account.",
        "Passwords are stored hashed - nobody can read them.",
    };
    static const char* helpTouch[4] = {            //phones: no Tab key
        "Tap the username line and type your username.",
        "Tap the password line, type it, then tap Enter.",
        "New here? A new username makes a new account.",
        "Passwords are stored hashed - nobody can read them.",
    };
    if (help[0] == NULL) {
        SDL_Color Light = {230,230,230};
        for (int i = 0; i < 4; i++) {
            SDL_Surface* hs = TTF_RenderText_Blended(font, ui_mobile ? helpTouch[i] : helpText[i], Light);
            if (hs == NULL)
                continue;
            help[i] = SDL_CreateTextureFromSurface(state->stateRenderer, hs);
            helpW[i] = hs->w;
            helpH[i] = hs->h;
            SDL_FreeSurface(hs);
        }
    }
    SDL_Rect panel = {104, 446, 446, 4 * 22 + 14};
    SDL_SetRenderDrawBlendMode(state->stateRenderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(state->stateRenderer, 0, 0, 0, 170);
    SDL_RenderFillRect(state->stateRenderer, &panel);
    for (int i = 0; i < 4; i++) {
        if (help[i] == NULL)
            continue;
        SDL_Rect r = {panel.x + (panel.w - helpW[i]) / 2, panel.y + 8 + i * 22, helpW[i], helpH[i]};
        SDL_RenderCopy(state->stateRenderer, help[i], NULL, &r);
    }
    //TTF_CloseFont(Arial);
}

static void submitLogin(LoginState* state) {
    if ((strlen(state->usernameText->build)>0) && (strlen(state->passwordText->build)>0)) {
        sendLoginRequest(yourPlayer,state->usernameText->build,state->passwordText->build);
        enterLoginSubstate(state,1);
    }
}

int processKeys_Login(LoginState* state, int keysym) {
    if (keysym == SDLK_RETURN || keysym == SDLK_KP_ENTER) {
        //Enter: log in once both are filled in, otherwise go to the empty field
        if (*(state->substate) != 0)
            return 0;
        int haveUser = strlen(state->usernameText->build) > 0;
        int havePass = strlen(state->passwordText->build) > 0;
        if (haveUser && havePass)
            submitLogin(state);
        else
            *(state->activeField) = haveUser ? 1 : 0;
        return 1;
    }
    if (*(state->activeField)==0) {
        if (addKey(state->usernameText,keysym) == 2) {
            *(state->activeField)=1;
            return 0;
        }
        return 1;
    }
    else if (*(state->activeField)==1) {
        if (addKey(state->passwordText,keysym) == 2) {
            *(state->activeField)=0;
            return 0;
        }
        return 1;
    }
    return 0;
}

void enterLoginSubstate(LoginState* state, int go2) {
    *(state->substate) = go2;
    switch (go2) {
        case 0: //return from login request ; invalid or error connecting
            *(state->buttons[0]->isVisible)=1;
            *(state->buttons[1]->isVisible)=1;
            printf("enter main state\n");
            state->infoText = "Invalid password.";
            break;
        case 1: //waiting for login request to be answered
            state->infoText = "Sending login request...";
            *(state->buttons[0]->isVisible)=0;
            *(state->buttons[1]->isVisible)=0;
            //state->infoText = "";
            printf("waiting for login request to be answered\n");
            break;
    }
}

void processClicks_Login(LoginState* state, int clickX, int clickY) {
    //clicking a field's line types into it
    if (clickX >= 110 && clickX <= 540) {
        if (clickY >= 240 && clickY <= 285) *(state->activeField) = 0;
        else if (clickY >= 312 && clickY <= 357) *(state->activeField) = 1;
    }
    for (int i=0; i<NUM_LOGIN_BUTTONS; i++) {
        int lowx = *(state->buttons[i]->absX);
        int highx = lowx+*(state->buttons[i])->width;
        int lowy = *(state->buttons[i]->absY);
        int highy = lowy+*(state->buttons[i])->height;
        if (clickX >= lowx && clickX <= highx && clickY >= lowy && clickY <= highy) {
            //clickButton(state->buttons[i]); //maybe unnecessary
            if (!*(state->buttons[i]->isVisible))
                return;
            switch (i) {
                case 0: // click "enter" button
                    submitLogin(state);
                    break;
                case 1: //click "exit" button
#ifdef __EMSCRIPTEN__
                    //on the website, Exit goes back to the game's blog page
                    EM_ASM({
                        if (window.gameExit) window.gameExit();
                        else window.location.href = '/gamedevc';
                    });
#endif
                    quitGUI();
                    shutDownClient();
                    break;
            }
        }
    }
}
