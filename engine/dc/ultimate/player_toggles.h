/* The player toggles' resident helpers (HANDOFF_toggles_player.md):
 * TOGGLE_CHARACTER_SELECT, TOGGLE_LIGHT_DASH_BUTTON, TOGGLE_FAST_MECHS and
 * TOGGLE_FULL_STORY. The game's sites call these under NONMATCHING only.
 * State is runtime-only: no save bytes besides the framework's. */
#ifndef ULTIMATE_PLAYER_TOGGLES_H
#define ULTIMATE_PLAYER_TOGGLES_H
#include <sg_xpt.h>

struct player;

/* TOGGLE_FAST_MECHS values */
enum { FAST_MECHS_OFF, FAST_MECHS_GROUND, FAST_MECHS_FULL };

/* character select. a stage type's list holds PLAY_AS_CHOICES entries: the
 * two base characters, then their other looks (speed: Sonic, Shadow, Amy,
 * Metal Sonic; hunt: Knuckles, Rouge, Tikal, Chaos 0; mech: Tails's mech,
 * Eggman's mech, Chao Walker, Dark Chao Walker) */
#define PLAY_AS_CHOICES 4
/* TRUE where a stage map cell of stage, owned by owner, takes the picker */
Bool ultimate_play_as_stage(int stage, int owner);
/* the list's entry the cell's own character starts at */
int ultimate_play_as_first(int owner);
/* TRUE where entry index of owner's list is open now (an other look needs
 * its base's top award and no costume theme) */
Bool ultimate_play_as_open(int owner, int index);
/* the next open entry after index, wrapping; index where none other is */
int ultimate_play_as_next(int owner, int index);
/* entry index's base character and whether it is the other look */
int ultimate_play_as_character(int owner, int index);
Bool ultimate_play_as_is_alt(int owner, int index);
/* the stage map's start: slot 0 plays stage, owner's, as character */
void ultimate_play_as_set(int stage, int owner, int character, Bool alt);
void ultimate_play_as_clear(void);
/* the makers' gate: TRUE where slot takes its character's other look in 1P */
Bool ultimate_play_as_alt(int slot);
/* TRUE where slot 0 plays another character's stage, or its other look */
Bool ultimate_play_as_swapped(void);
/* record's upgrades as a stage's breakables test them: Shadow standing in
 * on Sonic's stage counts Sonic's bounce bracelet */
Uint32 ultimate_break_upgrades(const struct player *record);

/* TOGGLE_LIGHT_DASH_BUTTON: the action sonic_test_action takes, given the
 * one it chose; -1 for none */
int ultimate_light_dash_pick(const struct player *record, int action);

/* TOGGLE_FAST_MECHS: at stage start (before the players are made) write
 * the mechs' rows of character_constants; restore puts them back */
void ultimate_fast_mechs_apply(void);
void ultimate_fast_mechs_restore(void);

/* TOGGLE_FULL_STORY. arm with SEQUENCE_HERO or SEQUENCE_DARK as the story
 * select starts that story. next, at a story table's end: the sequence to
 * run on into (the other story where its ending isn't seen, else the Last
 * story where both are), or SEQUENCE_NONE (and it disarms) */
void ultimate_full_story_arm(int sequence);
void ultimate_full_story_disarm(void);
int ultimate_full_story_next(void);

/* the menus' entry: clears play-as and Full Story, restores the mechs */
void ultimate_player_menu_entered(void);
#endif
