#ifndef H_CLIENT
#define H_CLIENT
#include "../gfx/GUI.h"
#include "communication/HandleReplies.h"
#include <pthread.h>
typedef struct {
    int * id;
    ReplyHandler* replyHandler;
} Client;
pthread_mutex_t clientLock;
Client * newClient();
void initClient(Client * me, ReplyHandler* rh, int assign);
void * startClient(void * arg); //for multithreading (native builds)
int clientConnect(); //open the connection
void clientPoll(); //send/receive; called every frame in the browser build
void yellAt(GUI * g, int flag);
void signalGUI(int flag);
void shutDownClient();
void sendMessage(char* send);
#endif
