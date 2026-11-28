/*

i got a lot of the original framework for the nonblocking networking for this client
somewhere online but i can't find the website i originally got it from

Networking now works in two modes:
  - native (macOS/Linux): a background thread connects and then polls the
    socket, sleeping briefly between polls so it doesn't burn a CPU core.
  - browser (Emscripten): there are no threads; the GUI's main loop calls
    clientPoll() every frame. Emscripten turns the socket into a WebSocket to
    the URL set in Module.websocket.url on the web page (the website relays
    it to the game server).

Messages in both directions end with a '\0'. Incoming data is buffered and
split on that, because one read can contain several messages or only part of
one.

*/

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <netdb.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include "client.h"
#include "../gfx/GUI.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define DEFAULT_HOST "127.0.0.1"
#define DEFAULT_PORT 10000      /* the port client will be connecting to */

#define MAXDATASIZE 1024        /* largest single message */
#define RECV_BUFFER 8192        /* room for several messages at once */

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static int shutDown;
char* sendText;
static int sendReady;
int sockfd;

static Client* activeClient = NULL;
static char recvBuffer[RECV_BUFFER];
static int recvLen = 0;

Client * newClient() {
    return (Client *) malloc(sizeof(Client));
}

void initClient(Client * me, ReplyHandler* rh, int assign) {
    printf("initClient\n");
    pthread_mutex_init(&clientLock,NULL);
    me->id=malloc(sizeof(int));
    *(me->id) = assign;
    sendText = malloc(sizeof(char)*MAXDATASIZE);
    sendReady=0;
    me->replyHandler = rh;
    sockfd = 0;
    activeClient = me;
}

void shutDownClient() {
    shutDown=1;
}

/* Opens the connection. Host and port can be overridden with the GAME_HOST
 * and GAME_PORT environment variables (native builds). Returns 0 on success
 * (in the browser, "connection in progress" counts as success). */
int clientConnect() {
    struct hostent *he;
    struct sockaddr_in their_addr; /* connector's address information */

    const char* hostname = getenv("GAME_HOST");
    if (hostname == NULL || *hostname == '\0')
        hostname = DEFAULT_HOST;
    const char* portEnv = getenv("GAME_PORT");
    int port = portEnv ? atoi(portEnv) : DEFAULT_PORT;
    if (port <= 0 || port > 65535)
        port = DEFAULT_PORT;

    if ((he=gethostbyname(hostname)) == NULL) {  /* get the host info */
        herror("gethostbyname");
        return -1;
    }
    if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        return -1;
    }
    memset(&their_addr, 0, sizeof(their_addr));
    their_addr.sin_family = AF_INET;      /* host byte order */
    their_addr.sin_port = htons(port);    /* short, network byte order */
    their_addr.sin_addr = *((struct in_addr *)he->h_addr);

    if (connect(sockfd, (struct sockaddr *)&their_addr, sizeof(struct sockaddr)) == -1) {
#ifdef __EMSCRIPTEN__
        if (errno == EINPROGRESS)   /* the WebSocket opens in the background */
            return 0;
#endif
        printf("error connecting to server - possibly offline\n"); //i had to add this message cuz i kept trying to test my client while the server wasn't running and getting really frustrated with this error
        return -1;
    }
    return 0;
}

/* Sends one message, '\0'-terminated. */
static void sendNow(const char* msg) {
    if (send(sockfd, msg, strlen(msg) + 1, MSG_NOSIGNAL) == -1)
        perror("send error");
    else
        printf("sent {%s}\n", msg);
}

/* Reads whatever has arrived and hands each complete message to the reply
 * handler. Also sends the pending message (native builds). Call often. */
void clientPoll() {
    if (sockfd <= 0 || activeClient == NULL)
        return;

    if (sendReady) {
        sendNow(sendText);
        sendReady=0;
        pthread_mutex_unlock(&clientLock);
    }

    while (1) {
        int room = RECV_BUFFER - 1 - recvLen;
        if (room <= 0) {            /* a runaway message: drop what we have */
            recvLen = 0;
            room = RECV_BUFFER - 1;
        }
        int got = recv(sockfd, recvBuffer + recvLen, room, MSG_DONTWAIT);
        if (got <= 0)
            break;                  /* nothing more right now */
        recvLen += got;
    }

    int start = 0;
    for (int i = 0; i < recvLen; i++) {
        if (recvBuffer[i] != '\0')
            continue;
        char* msg = recvBuffer + start;
        start = i + 1;
        if (*msg == '\0')
            continue;
        printf("<newmsg>%s</newmsg>\n", msg);
        handleReply(activeClient->replyHandler, msg);
    }
    if (start > 0) {
        memmove(recvBuffer, recvBuffer + start, recvLen - start);
        recvLen -= start;
    }
}

void * startClient(void * arg) {    /* native builds: runs on its own thread */
    Client * c = (Client*)arg;
    shutDown = 0;
    printf("startClient called\n");
    if (clientConnect() != 0)
        exit(1);
    while (shutDown!=1) {
        clientPoll();
        usleep(2000);               /* ~500 polls a second is plenty */
    }
    close(sockfd);
    free(c->id);
    free(c);
    return NULL;
}


void sendMessage(char* send) {
    if (strlen(send) >= MAXDATASIZE) {
        printf("message too long, not sent\n");
        return;
    }
#ifdef __EMSCRIPTEN__
    sendNow(send);                  /* single-threaded: send right away */
#else
    pthread_mutex_lock(&clientLock); /* released by the network thread after sending */
    strcpy(sendText,send);
    sendReady = 1;
#endif
}
