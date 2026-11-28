#ifndef H_SENDMESSAGE
#define H_SENDMESSAGE
#include "../client.h"
void messageToServer(char* m);
void sendLoginRequest(Player* p, char* user, char* pass);
void sendPlayerInfoRequest();
void sendUpdatePlayerCoordinatesRequest(int x, int y);
void sendLogoutRequest();
void sendInitialMapRequest();
void submitMapEdit(char* m);
void sendPublicChat(char* m);
#endif
