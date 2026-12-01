/* online play (PORTS.md#online): the session that links the console to the
 * game server, the remote players it puts in free player slots, and the
 * checks the game's own code makes of them */
#ifndef ENGINE_DC_ONLINE_ONLINE_H
#define ENGINE_DC_ONLINE_ONLINE_H

#include <sg_xpt.h>

/* a bit for each player slot a remote player fills */
extern Uint32 online_remote_slots;
#define ONLINE_REMOTE(slot) ((online_remote_slots >> (slot)) & 1)
/* the Chao World area the player is in, which the Chao module sets as it
 * loads one, or -1 */
extern Sint32 online_garden_area;

/* the session's step, once a frame from port_pad: the link, the server's
 * traffic, this console's state and the remote players */
void online_frame(void);
/* start or end online play: the port's chord, L and R with left */
void online_toggle(void);
/* a line naming the session's state for the port's note, or NULL before
 * online play first starts */
const char *online_status(void);
/* show text in the port's note for two seconds where it differs from the
 * text last shown (readout.c) */
void readout_status(const char *text);

/* the events consoles send each other (PROTOCOL.md) */
enum online_event {
    ONLINE_EVENT_STAGE = 1,
    ONLINE_EVENT_BOX = 2,
    ONLINE_EVENT_HIT = 3,
    ONLINE_EVENT_BOSS_DOWN = 4,
    ONLINE_EVENT_CLEAR = 5,
    ONLINE_EVENT_CHAT = 6,
    /* the host started a stage: u16 stage, u8 character */
    ONLINE_EVENT_START = 7,
    /* a console's cleared stages: a bit for each stage */
    ONLINE_EVENT_UNLOCKS = 8,
    ONLINE_EVENT_TOGGLES = 9 /* u8 count, count encoded choice bytes */
};

/* the menus' lobby (lobby.c) and the session it drives */
enum online_lobby_state {
    ONLINE_LOBBY_OFF,
    ONLINE_LOBBY_CONNECTING,
    ONLINE_LOBBY_FAILED,
    ONLINE_LOBBY_LOBBY, /* connected, in no room */
    ONLINE_LOBBY_ROOM
};
/* a room the server listed */
struct online_room {
    Uint16 number;
    Uint8 players, most;
    const char *host; /* the host's name */
};
/* start the session for the lobby, where it isn't running: no room is
 * joined until the lobby asks */
void online_connect(void);
/* end the session */
void online_disconnect(void);
int online_lobby_state(void);
/* the lobby's requests */
void online_quick(void);
void online_host_room(void);
void online_join(int room);
void online_leave(void);
void online_list(void);
/* the rooms of the last list, and the room's own facts */
int online_rooms(struct online_room *rooms, int most);
int online_room_number(void);
int online_room_players(void);
Bool online_hosting(void);
/* a start the host's game made, which this console follows: TRUE once for
 * each, with the stage and the character */
Bool online_take_start(Sint32 *stage, Sint32 *character);
/* as host, have everyone start stage as character now */
void online_start_all(int stage, int character);
/* TRUE where anyone in the room has cleared stage's first mission */
Bool online_stage_unlocked(int stage);
/* mark that the game now starting came from the lobby's room, or not. while
 * it is marked and the session is still in a room, the menus come back to
 * the room after the game, however it ends */
void online_mark_room_game(Bool on);
Bool online_room_game(void);

/* a stage clear this console made, which goes to the room: the rank the
 * stage gave, and its clock */
void online_cleared(int rank);

/* the leaderboards (engine/dc/ultimate/lboard, PROTOCOL.md): TRUE where the
 * session is welcomed and the server keeps boards; a frame to the server;
 * whether the session runs; and the leaderboard's hooks, its frames of the
 * kinds netcore leaves and its step each frame in the lobby or a room */
Bool online_leaderboards_ready(void);
void online_send(int kind, const void *bytes, int size);
Bool online_running(void);
extern void (*online_frame_hook)(int kind, const Uint8 *bytes, int size);
extern void (*online_poll_hook)(void);

#endif
