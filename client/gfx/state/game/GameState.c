#include "GameState.h"
#include "entity/Player.h"
#include "../../../net/communication/Codes.h"
#include "../../GUI.h"
#include "../../ui/UI.h"
#include "builder/Builder.h"
#include "../../../net/communication/BuilderNet.h"

GameState* newGameState() {
    return (GameState*) malloc(sizeof(GameState));
}

void initGameState(GameState* gs, SDL_Renderer* rend) {
    pthread_mutex_lock(&clientLock);
    gs->stateRenderer = rend;
    SDL_Surface* gameFrameSurf = IMG_Load("data/assets/gameframe.png");
    gs->gameFrameTexture = SDL_CreateTextureFromSurface(gs->stateRenderer,gameFrameSurf);
    SDL_FreeSurface(gameFrameSurf);
    //gs->buttons[0] = newButton();
    //initButton(gs->buttons[0],2,575,5);
    gs->gameMap = newMap();
    initMap(gs->gameMap,rend);
    gs->gameHUD = newHUD();
    initHUD(gs->gameHUD,rend);

    gs->cursorX = malloc(sizeof(int));
    gs->cursorY = malloc(sizeof(int));
    *(gs->cursorX) = 0;
    *(gs->cursorY) = 0;

    gameCPanel = newControlPanel();
    initControlPanel(gameCPanel,rend);
    gameInfoBox = newInfoBox();
    initInfoBox(gameInfoBox);
    pthread_mutex_unlock(&clientLock);
    //sendPlayerInfoRequest();
}

void deleteGameState(GameState* gs) {
    SDL_DestroyTexture(gs->gameFrameTexture);
}

void renderGameState(GameState* gs) {
    if (gs==NULL)
        return;
    if (gs->stateRenderer==NULL || gs->gameFrameTexture==NULL)
        return;
    ui_beginFrame();
    SDL_RenderCopy(gs->stateRenderer,gs->gameFrameTexture,NULL,NULL);
    renderMap(gs->gameMap,yourPlayer);       //tiles, other players, you
    npcs_render();
    builder_renderMapLayer();                //editor grid/painting, NPC clicks
    renderHUD(gs->gameHUD,gs->stateRenderer);
    builder_renderPanel();                   //the control panel (bottom right)
    renderInfoBox(gameInfoBox,gs->stateRenderer);
    builder_renderOverlays();                //dialogue box, popups, editors, world map
    ui_endFrame();
    net_pump();                              //queued art requests
}

void processKeys_Game(GameState* gs, int keysym) {
    int x = *(yourPlayer->absX), y = *(yourPlayer->absY);
    int nx = x, ny = y;
    switch (keysym) {
        case SDLK_DOWN:  ny++; break;
        case SDLK_UP:    ny--; break;
        case SDLK_LEFT:  nx--; break;
        case SDLK_RIGHT: nx++; break;
        case SDLK_ESCAPE:
            dialogueBox_close();
            return;
    }
    if (nx != x || ny != y) {
        if (builder_allowMove(nx,ny))
            sendUpdatePlayerCoordinatesRequest(nx,ny);
        return;
    }
    processKeys_infoBox(gameInfoBox,keysym); //chat: Enter sends, Backspace deletes
}

void processClicks_Game(GameState* gs, int clickX, int clickY) {
    //the map, control panel and builder windows handle their own clicks
    processClicks_HUD(gs->gameHUD,clickX,clickY);
}

void processMouseMotion_Game(GameState* gs, int x, int y) {
    *(gs->cursorX) = x;
    *(gs->cursorY) = y;
}

void setCursor(int id) {
    printf("setting the cursor\n");

    char buf[6];
    sprintf(buf,"%d",id);
    char* filepath = malloc(strlen("data/assets/map/.png")+TILE_DATA_SIZE+strlen(buf)+8);
    strcpy(filepath,"data/assets/map/");
    strcat(filepath,buf);
    strcat(filepath,".png");

    SDL_Surface* cursorSurface = IMG_Load(filepath);
    yourPlayer->guiSprites->gameCursor = SDL_CreateTextureFromSurface(yourPlayer->guiSprites->renderer,cursorSurface);
    SDL_FreeSurface(cursorSurface);
    *(yourSettings->cursorID) = id;

    free(filepath);
}
