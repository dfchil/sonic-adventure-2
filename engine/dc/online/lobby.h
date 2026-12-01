/* the online lobby, the new menu's ONLINE button (PORTS.md#online). it
 * connects, lists rooms, and in a room lets the host pick what everyone
 * plays: the story in order, a stage anyone in the room has cleared, or
 * Chao World. the other players follow the host's starts */
#ifndef ENGINE_DC_ONLINE_LOBBY_H
#define ENGINE_DC_ONLINE_LOBBY_H

#include <sg_xpt.h>

/* the rows the new menu's task draws plates for: count of them from
 * LOBBY_FIRST_Y down by LOBBY_ROW_STEP, cursor's lit */
#define LOBBY_ROWS 6
#define LOBBY_FIRST_Y 100.0F
#define LOBBY_ROW_STEP 45.0F
struct lobby_rows {
    Bool shown;
    Sint32 count;
    Sint32 cursor; /* on the screen, from 0 */
};
extern struct lobby_rows lobby_rows;

/* what lobby_step asks of the new menu */
enum lobby_result {
    LOBBY_STAY,
    LOBBY_BACK,   /* back to the top buttons */
    LOBBY_PLAY,   /* the stage is set: leave the menus */
    LOBBY_STORY,  /* the host opens the story select */
    LOBBY_STAGES  /* the host opens the stage select */
};

/* open the lobby: connect where the session isn't running */
void lobby_begin(void);
/* a step of the lobby, which draws its text */
int lobby_step(void);

#endif
