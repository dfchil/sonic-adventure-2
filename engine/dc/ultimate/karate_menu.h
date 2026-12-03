/* Battle's Chao Karate menus (engine/dc/ultimate/karate_menu.c) */
#ifndef ENGINE_DC_ULTIMATE_KARATE_MENU_H
#define ENGINE_DC_ULTIMATE_KARATE_MENU_H
#include <ninja.h>
#include <sg_xpt.h>

struct chao_save;

enum karate_screen {
    KARATE_SCREEN_MODE,
    KARATE_SCREEN_CHAO,
    KARATE_SCREEN_LEVEL
};
enum karate_mode { KARATE_MODE_TOURNAMENT, KARATE_MODE_INTERLEAGUE };
enum karate_menu_result {
    KARATE_MENU_OPEN,
    KARATE_MENU_START,
    KARATE_MENU_QUIT
};

/* the menus' art, cells and words: FALSE where the disc lacks them */
Bool karate_menu_load(void);
void karate_menu_release(void);
void karate_menu_start(void);
/* a frame of the menus: a karate_menu_result */
int karate_menu_step(void);
void karate_menu_draw(void);
int karate_menu_screen(void);
/* the chooser's highlighted Chao, or NULL off the chooser */
struct chao_save *karate_menu_highlighted(void);
/* whose turn it is to choose, 0 or 1 */
int karate_menu_picker(void);
void karate_menu_result(int *mode, int *level, struct chao_save **first,
                        struct chao_save **second);

enum karate_caption {
    KARATE_CAPTION_NONE,
    KARATE_CAPTION_ROUND,
    KARATE_CAPTION_FIGHT,
    KARATE_CAPTION_TIME_OUT,
    KARATE_CAPTION_MATCH_OVER,
    KARATE_CAPTION_WIN,
    KARATE_CAPTION_LOSE,
    KARATE_CAPTION_DRAW,
    KARATE_CAPTION_CHAMPION
};
/* the match's HUD, in Battle's art (lbl_71_data_CA8) */
struct karate_hud {
    char names[2][8];
    Float hp[2], zeal[2]; /* shares of full */
    int seconds, round, caption;
};
void karate_hud_draw(const struct karate_hud *h);
/* a Chao's name as text (its record's name, from the Chao names' code) */
void karate_name_text(const struct chao_save *save, char *out);

#endif
