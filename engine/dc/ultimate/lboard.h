/* the PC/360 leaderboards (ULTIMATE.md, Leaderboards; PROTOCOL.md): the
 * save's bests uploaded to the adventure-online server, and the screen that
 * lists its boards, from the main menu's extras and the pause menu. It lives
 * in the Ultimate area (system/areas.h) */
#ifndef ENGINE_DC_ULTIMATE_LBOARD_H
#define ENGINE_DC_ULTIMATE_LBOARD_H
#include <sg_xpt.h>

/* whether the screen can open: the disc holds its art */
Bool lboard_available(void);
/* the main menu opened: send the save's bests once the session allows (the
 * PC's upload at the main menu) */
void lboard_menu_entered(void);
/* open the screen, from the main menu or over a paused stage */
void lboard_enter(int from_pause);
/* a step of the screen and its draw: FALSE once it has closed */
Bool lboard_frame(void);
/* the pause menu's row, in a text language */
const char *lboard_pause_label(int language);

#endif
