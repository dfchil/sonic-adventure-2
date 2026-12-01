/* the leaderboards' parts (engine/dc/ultimate/lboard.h) */
#ifndef ENGINE_DC_ULTIMATE_LBOARD_BLOB_H
#define ENGINE_DC_ULTIMATE_LBOARD_BLOB_H
#include <sg_xpt.h>

/* PROTOCOL.md's leaderboard kinds */
#define LB_SUBMIT 12
#define LB_QUERY 13
#define LB_STORED 75
#define LB_PAGE 76

#define LB_BOARDS 37
#define LB_PAGE_ROWS 10
#define LB_NAME 16
/* a board's best: score (a time board's, its time) and time, hundredths */
struct lb_entry {
    Uint8 board;
    Uint32 score, time;
};

/* upload.c: the save's bests by board, the uploads */
int lb_entries(struct lb_entry *out);
Bool lb_time_board(int board);
void lb_upload_arm(void);
Bool lb_upload_busy(void);
void lb_upload_poll(void);
void lb_upload_stored(const Uint8 *bytes, int size);
void lb_upload_reset(void);

/* screen.c */
void lb_screen_enter(int from_pause);
Bool lb_screen_frame(void);
Bool lb_screen_available(void);
void lb_screen_page(const Uint8 *bytes, int size);
void lb_screen_reset(void);

#endif
