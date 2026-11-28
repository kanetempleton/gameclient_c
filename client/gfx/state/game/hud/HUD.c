#include "HUD.h"
#include "SDL2/SDL_image.h"
#include <stdlib.h>
#include "../map/Map.h"
#include "menus/SettingsMenu.h"
#include "../../../GUI.h"
#include "../../../../net/client.h"
#include "../../../../net/communication/SendMessage.h"
#include "menus/PlayerInfoMenu.h"
#include "../builder/Builder.h"
#include "../../../ui/UI.h"
#include <stdio.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif


GameHUD* newHUD() {
    return (GameHUD*)malloc(sizeof(GameHUD));
}
void initHUD(GameHUD* hud, SDL_Renderer* r) {
    hud->activeMenu = malloc(sizeof(int));
    *(hud->activeMenu) = 0;
    for (int i=0; i<NUMBER_OF_MENUS; i++) {
        char* fileName = malloc(3+strlen("data/assets/interface/hud/icons/.png"));
        char* iconNum = malloc(3);
        sprintf(iconNum,"%d",i);
        strcpy(fileName,"data/assets/interface/hud/icons/");
        strcat(fileName,iconNum);
        strcat(fileName,".png");
        SDL_Surface* iconSurf = IMG_Load(fileName);
        hud->menuIcon[i] = SDL_CreateTextureFromSurface(r,iconSurf);
        SDL_FreeSurface(iconSurf);
        free(iconNum);
        free(fileName);

        hud->hudMenu[i] = newHUDMenu();
        initHUDMenu(hud->hudMenu[i],i);
        //hud->hudMenu[i]->renderer = r;
    }

    SDL_Surface* selSurf = IMG_Load("data/assets/interface/hud/selected.png");
    hud->selectIcon = SDL_CreateTextureFromSurface(r,selSurf);
    SDL_FreeSurface(selSurf);

    SDL_Surface* frameSurf = IMG_Load("data/assets/interface/hud/hudframe.png");
    hud->frameImage = SDL_CreateTextureFromSurface(r,frameSurf);
    SDL_FreeSurface(frameSurf);

    initializeAllMenus(hud);

}
void renderHUD(GameHUD* hud, SDL_Renderer* r) {
    SDL_Rect frameRect = {HUD_START_X,HUD_START_Y,HUD_WIDTH,HUD_HEIGHT};
    SDL_Rect selectRect = {HUD_START_X+TILE_SIZE*(*(hud->activeMenu)%(NUMBER_OF_MENUS/2))+1,
                            HUD_START_Y+TILE_SIZE*(*(hud->activeMenu)/(NUMBER_OF_MENUS/2))+1,
                            TILE_SIZE-2,TILE_SIZE-2};

    SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hudframe,NULL,&frameRect);
    SDL_RenderCopy(Main_Renderer,hud->selectIcon,NULL,&selectRect);

    for (int i=0; i<NUMBER_OF_MENUS; i++) {
        SDL_Rect iconRect = {HUD_START_X+TILE_SIZE*(i%(NUMBER_OF_MENUS/2))+1,
                                HUD_START_Y+TILE_SIZE*(i/(NUMBER_OF_MENUS/2))+1,
                                TILE_SIZE-2,TILE_SIZE-2};
        switch (i) {
            case 0:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud0,NULL,&iconRect);
                break;
            case 1:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud1,NULL,&iconRect);
                break;
            case 2:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud2,NULL,&iconRect);
                break;
            case 3:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud3,NULL,&iconRect);
                break;
            case 4:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud4,NULL,&iconRect);
                break;
            case 5:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud5,NULL,&iconRect);
                break;
            case 6:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud6,NULL,&iconRect);
                break;
            case 7:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud7,NULL,&iconRect);
                break;
            case 8:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud8,NULL,&iconRect);
                break;
            case 9:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud9,NULL,&iconRect);
                break;
            case 10:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud10,NULL,&iconRect);
                break;
            case 11:
                SDL_RenderCopy(Main_Renderer,yourPlayer->guiSprites->hud11,NULL,&iconRect);
                break;
        }
        //SDL_RenderCopy(Main_Renderer,hud->menuIcon[i],NULL,&iconRect);
        //SDL_RenderCopy(Main_Renderer,hud->menuIcon2[i],NULL,&iconRect2);
    }
    tabs_render(*(hud->activeMenu));
    int unread = tabs_unreadMessages();
    if (unread > 0) {                      /* badge on the messages icon */
        char n[8];
        snprintf(n, sizeof(n), "%d", unread > 99 ? 99 : unread);
        int w = ui_textWidth(UI_FONT_SMALL, n) + 6;
        SDL_Rect badge = {HUD_START_X + TILE_SIZE * (CHAT_MENU_ID % 6) + TILE_SIZE - w - 1, HUD_START_Y + TILE_SIZE + 1, w, 13};
        ui_fill(badge, 0xd01010ff);
        ui_outline(badge, 0x000000ff);
        ui_textCentered(UI_FONT_SMALL, badge, 0xffffffff, n);
    }
}
void switchToMenu(GameHUD* hud, int switchTo) {
    *(hud->activeMenu)=switchTo;
}
void processClicks_HUD(GameHUD* hud, int clickX, int clickY) {
    if (clickX>=HUD_START_X && clickX<=(HUD_START_X+HUD_WIDTH)
        && clickY >= HUD_START_Y && clickY <= (HUD_START_Y+TILE_SIZE*2)) {
            int spaceNum = (clickX - HUD_START_X)/TILE_SIZE + (NUMBER_OF_MENUS/2)*((clickY - HUD_START_Y)/TILE_SIZE);
            if (spaceNum < 0 || spaceNum >= NUMBER_OF_MENUS)
                return;
            if (spaceNum == WORLDMAP_MENU_ID) { //opens a window instead of a menu
                worldMap_open();
                return;
            }
            if (spaceNum == BLANK2_MENU_ID) //no tab here yet
                return;
            switchToMenu(hud,spaceNum);
    }
}




void initializeAllMenus(GameHUD* hud) {
    initSettingsMenu(hud->hudMenu[SETTINGS_MENU_ID]);
    initPlayerInfoMenu(hud->hudMenu[PLAYERINFO_MENU_ID]);
}
