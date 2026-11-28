#include "HandleReplies.h"
#include "Codes.h"
#include "SendMessage.h"
#include <string.h>
#include "../../gfx/state/game/infobox/InfoBox.h"
#include <pthread.h>
#include "BuilderNet.h"
#include "../../gfx/ui/UI.h"
#include "../../gfx/state/game/builder/Builder.h"

/* Like strtok(s, ";+;") but splits on the exact separator, so a ';' or '+'
 * inside chat text doesn't cut the message short. */
static char* tokPos = NULL;
static char* xtok(char* s) {
    if (s != NULL)
        tokPos = s;
    if (tokPos == NULL)
        return NULL;
    char* start = tokPos;
    char* hit = strstr(tokPos, SPLIT);
    if (hit) {
        *hit = '\0';
        tokPos = hit + strlen(SPLIT);
    } else {
        tokPos = NULL;
    }
    return start;
}

ReplyHandler* newReplyHandler() {
    return (ReplyHandler*)malloc(sizeof(ReplyHandler));
}

void initReplyHandler(ReplyHandler* rh, GUI* g) {
    rh->gui = g;
}

void deleteReplyHandler(ReplyHandler* rh) {
    deleteGUI(rh->gui);
    free(rh);
}
int globalI = 0;
void handleReply(ReplyHandler* rh, char* repl) {
    if (builderNet_handle(repl))
        return;                     /* map editor, tiles, NPCs, world map */
    //pthread_mutex_lock(&guiLock);
    //pthread_mutex_lock(&clientLock);
    if (strcmp(repl,"successlogin")==0) {
        //enter the game
        initGameState(rh->gui->gameState,rh->gui->loginState->stateRenderer);
        deleteLoginState(rh->gui->loginState);
        *(rh->gui->currentState) = 1;
        printf("enter the game!!!!!\n");
        //sendPlayerInfoRequest();
    }
    else if (strcmp(repl,"createnewprofile")==0) {
        //enter the game
        printf("MAKE A NEW PROFILE!!!!!\n");
        initGameState(rh->gui->gameState,rh->gui->loginState->stateRenderer);
        deleteLoginState(rh->gui->loginState);
        *(rh->gui->currentState) = 1;
        //sendPlayerInfoRequest();
    }
    else if (strcmp(repl,"invalidlogin")==0) {
        //reject
        enterLoginSubstate(rh->gui->loginState,0);
    }
    else {
        char *token;
        token=xtok(repl);
        int t=0;
        int getInfo = 0;
        int getID = 0;
        int updatePos = 0;
        int getMap = 0;
        int showPlr = 0;
        int showX = 0;
        int showY = 0;
        int oldX = 0;
        int oldY = 0;
        int hideID = -1;
        int hidePlayer = 0;
        int showPlayerID = -1;
        int throwInfoboxMsg = 0;
        int publicChatSend = 0;
        int publicChatRecv = 0;
        int showNPC = 0;
        int showNPCid = 0;
        int x=250;
        int y=250;
        char* publicChatFrom;
        char* publicChatMsg;
        int npcLvl = 0;
        int npcOptions[NUM_NPC_CLICK_OPTIONS];
        for (int i=0; i<NUM_NPC_CLICK_OPTIONS; i++) {
            npcOptions[i]=0;
        }
        while( token != NULL ) {
            if (strcmp(token,HALT)==0) {
                t=0;
                token = xtok(NULL);
                continue;
            }
            if (t==0) { //first word in packet
                if (strcmp(token,PLAYER_INFO_RESPONSE)==0) {
                    printf("trying to update player info\n");
                    getInfo=1;
                }
                else if (strcmp(token,SEND_PLAYER_MAP)==0) {
                    getMap = 1;
                }
                else if (strcmp(token,SEND_PLAYER_ID)==0) {
                    getID = 1;
                }
                else if (strcmp(token,SEND_PLAYER_COORDS)==0) {
                    updatePos = 1;
                }
                else if (strcmp(token,LOGOUT_PLAYER)==0) {
                    builder_setEditing(0);
                    builder_reset();
                    initLoginState(rh->gui->loginState,rh->gui->gameState->stateRenderer);
                    deleteGameState(rh->gui->gameState);
                    *(rh->gui->currentState) = 0;
                    resetPlayer(yourPlayer);
                }
                else if (strcmp(token,SHOW_PLAYER)==0) {
                    showPlr=1;
                }
                else if (strcmp(token,HIDE_PLAYER)==0) {
                    hidePlayer = 1;
                }
                else if (strcmp(token,SEND_INFOBOX_MSG)==0) {
                    throwInfoboxMsg = 1;
                }
                else if (strcmp(token,PUBLIC_CHAT_FROM)==0) {
                    publicChatRecv = 1;
                }
                else if (strcmp(token,SHOW_NPC)==0) {
                    showNPC=1;
                }
            }
            if (t==1) { //2nd word in packet
                if (getInfo || updatePos) {
                    x=strtol(token,NULL,10);
                }
                if (getID) {
                    int id = strtol(token,NULL,10);
                    *(yourPlayer->playerId) = id;
                    //pthread_mutex_unlock(&guiLock);
                    pthread_mutex_unlock(&clientLock);
                    messageToServer(PLAYER_INFO_REQUEST);
                }
                else if (getMap) {
                    getMap = strtol(token,NULL,10);
                }
                else if (showPlr) {
                    showPlayerID = strtol(token,NULL,10);
                    //showX = strtol(token,NULL,10);
                }
                else if (hidePlayer) {
                    hideID = strtol(token,NULL,10);
                }
                else if (throwInfoboxMsg) {
                    char txtsend[256];
                    snprintf(txtsend,sizeof(txtsend),"%s",token);
                    while ((token = xtok(NULL)) != NULL) {
                        size_t l = strlen(txtsend);
                        snprintf(txtsend+l,sizeof(txtsend)-l," %s",token);
                    }
                    pthread_mutex_unlock(&clientLock);
                    addEntryToInfoBox(gameInfoBox,"->",txtsend);
                    break;
                }
                else if (publicChatRecv) {
                    publicChatFrom = malloc(strlen(token)+1);
                    strcpy(publicChatFrom,token);
                }
                else if (showNPC) {
                    showNPCid=strtol(token,NULL,10);
                }
            }
            if (t==2) { //3rd word
                if (getInfo) {
                    y=strtol(token,NULL,10);
                    printf("setting player coords1\n");
                    int sec = computeMapDataSection(x,y);
                    *(yourPlayer->mapSection) = sec;
                    setPlayerCoordinates(yourPlayer,x,y);
                    initGameState(rh->gui->gameState,rh->gui->loginState->stateRenderer);
                    deleteLoginState(rh->gui->loginState);
                    *(rh->gui->currentState) = 1;
                    pthread_mutex_unlock(&clientLock);
                    sendInitialMapRequest();
                    net_requestCatalog();   //tile and NPC libraries for the builder
                }
                else if (updatePos) {
                    y=strtol(token,NULL,10);
                    printf("setting player coords2\n");
                    setPlayerCoordinates(yourPlayer,x,y);
                    //entered another chunk (walking or travelling): load it
                    int sec = computeMapDataSection(x,y);
                    pthread_mutex_unlock(&clientLock);
                    if (sec!=*(yourPlayer->mapSection)) {
                        *(yourPlayer->mapSection) = sec;
                        clearRenderMapData(rh->gui->gameState->gameMap);
                        sendInitialMapRequest();
                    }
                }
                else if (getMap==5) {
                    pthread_mutex_unlock(&clientLock);
                    updateMapString(rh->gui->gameState->gameMap,token);
                    builder_onMapLoaded();
                    /*for (int i=0; i<12; i++) {
                        *(rh->gui->gameState->gameMap->mapstring+i) = token[i];
                    }*/
                    //strcpy(rh->gui->gameState->gameMap->mapstring,token);
                }
                else if (showPlr) {
                    showX = strtol(token,NULL,10);
                }
                else if (hidePlayer) {
                    showX = strtol(token,NULL,10);
                }
                else if (publicChatRecv) {
                    //publicChatMsg = malloc(strlen(token)+1);
                    //char* msgp = malloc(51);
                    /*strcpy(msgp,token);
                    while (token!=NULL) {
                        strcat(msgp,token);
                        token = xtok(NULL);
                    }*/
                    printf("gonna add chat entry: %s,%s\n",publicChatFrom,token);
                    addEntryToInfoBox(gameInfoBox, publicChatFrom, token);
                    players_onChat(publicChatFrom, token); //yellow text over their head
                    free(publicChatFrom);
                    pthread_mutex_unlock(&clientLock);
                    break;
                }
                else if (showNPC) {
                    showX = strtol(token,NULL,10);
                }
            }
            if (t==3) { //4th word
                if (showPlr) {
                    showY = strtol(token,NULL,10);
                }
                else if (hidePlayer) {
                    showY = strtol(token,NULL,10);
                    pthread_mutex_unlock(&clientLock);
                    if (showX>=0 && showY>=0) //-1 means "nowhere yet"
                        *(rh->gui->gameState->gameMap->rendPlayers[showX%MAP_WIDTH][showY%MAP_HEIGHT])=-1;
                }
                else if (showNPC) {
                    showY = strtol(token,NULL,10);

                }
            }
            if (t==4) { //5th word
                if (showPlr) {
                    oldX = strtol(token,NULL,10);
                }
                else if (showNPC) {
                    npcLvl=strtol(token,NULL,10);
                    //printf("[NPC] show %d at %d,%d\n",showNPCid,showX,showY);
                    //createNPC(mainGUI->entityManager,showNPCid,showX,showY,0,token);
                }
            }
            if (t==5) { //6th word
                if (showPlr) {
                    oldY = strtol(token,NULL,10);
                    pthread_mutex_unlock(&clientLock);
                    if (showPlayerID!=*(yourPlayer->playerId)) {
                        if ((showX/MAP_WIDTH)==((*(yourPlayer->absX))/MAP_WIDTH) &&
                            (showY/MAP_HEIGHT)==((*(yourPlayer->absY))/MAP_HEIGHT)) {
                                if (oldX>=0&&oldY>=0) {
                                    *(rh->gui->gameState->gameMap->rendPlayers[oldX%MAP_WIDTH][oldY%MAP_HEIGHT])=-1;
                                }
                                if (showX>=0 && showY>=0)
                                    *(rh->gui->gameState->gameMap->rendPlayers[showX%MAP_WIDTH][showY%MAP_HEIGHT])=1;
                            }
                    }
                }
                else if (showNPC) {
                    for (int i=0; i<NUM_NPC_CLICK_OPTIONS; i++) {
                        char* fme = malloc(2);
                        fme[0]=token[i];
                        fme[1]='\0';
                        //strcpy(fme,token[i]);
                        npcOptions[i]=strtol(fme,NULL,10);
                        free(fme);
                        printf("setting option %d to %d\n",i,npcOptions[i]);
                    }
                }
            }
            token = xtok(NULL);
            t++;
        }
        printf("unlocking gui...\n");
        pthread_mutex_unlock(&clientLock);
        pthread_mutex_unlock(&guiLock);
    }

}
