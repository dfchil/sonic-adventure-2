/* the Dreamcast's emblem screen (modules/shared/emblem.c) in the race
 * entrance's overlay, for Karate's emblems (ULTIMATE.md, step 9): the
 * race and the stages link their own copies the same way */
#include "shared/emblem.c"

/* the congratulations come where an emblem unlocks something (the 180th);
 * the stages and the race carry them, with all the game's text, which this
 * overlay has no room for. Karate's screen closes as one with nothing to
 * unlock, and the unlock waits for the next stage's or race's screen */
void congratulations_start(void)
{
    emblem_screen_open = 0;
}
