#ifndef H_BUILDERNET
#define H_BUILDERNET
/* Messages for the builder tools (see the server's Codes.h for the list). */

/* splits s in place on the exact string delim; returns the piece count */
int splitExact(char* s, const char* delim, char** out, int max);

/* returns 1 if msg was a builder message (and handles it) */
int builderNet_handle(char* msg);

void net_requestCatalog(void);
void net_pump(void);              /* call every frame: sends queued art requests */
void net_resetQueues(void);
void net_requestTileArt(int id);
void net_requestNpcArt(int id);
void net_saveChunk(int section, const char* mapData);
/* props: walkable, slow %, damage per second, swim */
void net_createTile(int walk, int slow, int dps, int swim, const char* name, const char* art);
/* move: "wander,cross,maxhit,def,respawn" */
void net_createNpc(int level, int hp, int talk, int attack, const char* name, const char* art, const char* move);
/* art NULL = keep the picture */
void net_editTile(int id, int walk, int slow, int dps, int swim, const char* name, const char* art);
void net_editNpc(int id, int level, int hp, int talk, int attack, const char* name, const char* art, const char* move);
void net_spawnNpc(int type, int x, int y, const char* dialogue);
void net_removeNpc(int key);
void net_setDialogue(int key, const char* dialogue);
void net_talkTo(int key);
void net_fetchDialogue(int key);
void net_dialogueAction(int key, int action); /* a scripted reply (the tutorial) */
void net_equip(int invSlot);
void net_unequip(int equipSlot);
void net_attack(int npcKey);
void net_pickUp(int groundId);
void net_chooseSkill(const char* skill);   /* "power" or "health" */         /* for the dialogue editor: no need to stand next to it */
void net_requestWorldMap(void);
void net_travel(int section);
void net_setLook(const char* look);
void net_requestMinimap(void);
void net_checkPlayer(const char* name);
void net_sendPm(const char* to, const char* text);
void net_openConvo(const char* other);
void net_changePassword(const char* oldPass, const char* newPass);
#endif
