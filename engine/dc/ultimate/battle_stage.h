/* Battle's 2P stages (ULTIMATE.md, step 10): each is a variant of a stage
 * the Dreamcast has, run by that stage's own module with Battle's land, set,
 * cameras and music in place of the Dreamcast's. the versus select names the
 * variant before the stage starts; the stage keeps its own number */
#ifndef ENGINE_DC_ULTIMATE_BATTLE_STAGE_H
#define ENGINE_DC_ULTIMATE_BATTLE_STAGE_H
#include <ninja.h>
#include <sg_xpt.h>

struct land_table;

/* play Battle's stage number (46 to 59) as a variant of its base stage, or
 * none with 0. returns the base stage to play, or -1 for a number without
 * one */
int battle_stage_choose(int battle);
/* the variant chosen, or 0 */
int battle_stage_current(void);
/* the number the stage's files take: the variant's, or stage */
int battle_stage_file_number(int stage);
/* the land to start and build in place of own: the variant's, read into the
 * top of the stage's model area the first time, or own where none is chosen
 * or it doesn't load */
struct land_table *battle_stage_land(struct land_table *own);
/* where the stage's builds into its model area must stop: below the
 * variant's land where one is placed, else DEMO_AREA */
Uint8 *battle_stage_build_end(void);
/* the variant's land's texture list where texlist is the land's it stands
 * in for, else texlist: the stage's objects take textures by name from the
 * land's list (texture_load_shared), and the variant's holds them
 * (tools/battle/assets.py, BATTLE_LAND_EXTRAS) */
NJS_TEXLIST *battle_stage_texlist(NJS_TEXLIST *texlist);
/* Battle's 2P intro place for player (0 or 1) of a character's table (0 to
 * 5: Sonic, Shadow, Knuckles, Rouge, Eggman's mech, Tails's mech; its
 * BT_INTROS.BIN), into ang_y and pos: the variant's place where one is
 * chosen, else the current stage's where dc_has is FALSE (the Dreamcast's
 * table lacks it). FALSE where Battle has none either */
Bool battle_stage_intro(int table, int player, Bool dc_has, Sint32 *ang_y,
                        NJS_POINT3 *pos);
/* Battle's start place, as battle_stage_intro: place 0 one player, 1
 * player 0, 2 player 1, of a character's table (0 to 8 in the Dreamcast's
 * stage.c order; its BT_STARTS.BIN) */
Bool battle_stage_start(int table, int place, Bool dc_has, Sint32 *ang_y,
                        NJS_POINT3 *pos);
/* the variant's own lights file in place of its base's light file name, or
 * name */
const char *battle_stage_light(const char *name);
/* Battle's 2P stage select's cursor (battle_versus.c), kept here, as the
 * menus' module reloads after each game: four bytes, type, tier, slot,
 * and the number of battles less one (0 or 2) */
Sint8 *battle_stage_select_cursor(void);
/* the variant's music in place of name, or name */
const char *battle_stage_music(const char *name);

#endif
