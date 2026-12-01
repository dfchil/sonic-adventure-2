#ifndef ULTIMATE_TOGGLES_PAGE_H
#define ULTIMATE_TOGGLES_PAGE_H
#include "engine/dc/ultimate/toggles.h"
/* Advertise supplies drawing: no resident pointer survives the call. */
struct ultimate_page_view {
    int top, cursor, count;
    enum ultimate_toggle rows[TOGGLE_COUNT];
    Float fade;
};
void ultimate_page_open(void);
void ultimate_page_reset(void);
void ultimate_page_close(void);
Bool ultimate_page_shown(void);
/* -1 closed, 0 unchanged, 1 changed. Sounds use the game's resident API. */
int ultimate_page_step(void);
void ultimate_page_animate(void);
const struct ultimate_page_view *ultimate_page_view(void);
const char *ultimate_toggle_label(enum ultimate_toggle t);
const char *ultimate_toggle_help(enum ultimate_toggle t);
const char *ultimate_toggle_word(enum ultimate_toggle t, int value);
#endif
