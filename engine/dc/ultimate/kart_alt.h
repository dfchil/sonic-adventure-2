/* Battle's hidden karts (ULTIMATE.md, "Battle's hidden karts"): each of the
 * kart race's six drivers has a second kart, opened by the driver's
 * FLAG_RANKED and chosen with Y on the driver step, with its own model,
 * handling, launch and boost sounds, preview stats and portrait; and
 * Battle's race voices. Linked into the advertise and cart overlays */
#ifndef ENGINE_DC_ULTIMATE_KART_ALT_H
#define ENGINE_DC_ULTIMATE_KART_ALT_H
#include <ninja.h>
#include <sg_xpt.h>

#include "system/game_state.h"

struct cart_tuning;
struct save_kart_record;

/* the menu tells the race which players drive their hidden kart: bit p for
 * player p. no code of the original game reads game_state.unk_84 */
#define KART_ALT_BITS (game_state.unk_84[0])
/* the hidden karts, by kart model less CART_MODEL_SONIC: Sonic, Knuckles,
 * Tails, Eggman, Shadow, Rouge */
#define KART_ALT_KARTS 6
/* the kart menu's drivers, in its order: Sonic, Tails, Knuckles, Shadow,
 * Eggman, Rouge */
#define KART_ALT_DRIVERS 6

/* read the karts (BT_KART_ALT.PRS) and their textures (BT_KARTEX_TEX.PRS),
 * and with portraits the menu's HIDE portraits (BT_KARTRACE_SPRX.PRS):
 * FALSE, with nothing kept, where the disc lacks any */
Bool kart_alt_load(Bool portraits);
void kart_alt_release(void);
Bool kart_alt_ready(void);
NJS_CNK_OBJECT *kart_alt_object(int kart);
NJS_TEXLIST *kart_alt_textures(void);
NJS_TEXLIST *kart_alt_portraits(void);
/* the HIDE portraits' cells on kart_alt_portraits, by character code
 * (kart_alt_character_cell) */
extern NJS_TEXANIM kart_alt_portrait_cells[KART_ALT_KARTS];
int kart_alt_character_cell(int character);

/* whether the menu's driver (0 to 5) has its hidden kart open */
Bool kart_alt_open(int driver);
/* the driver's hidden kart (by kart model less CART_MODEL_SONIC), and its
 * preview stats (four bars) */
int kart_alt_driver_kart(int driver);
const Sint32 *kart_alt_driver_stats(int driver);

/* a hidden kart's handling */
const struct cart_tuning *kart_alt_tuning(int kart);
/* the race's karts whose slot a hidden kart took: by kart model */
void kart_alt_set_slot(int model, Bool on);
Bool kart_alt_slot(int model);
/* a hidden kart's launch (0) or boost (1) sound, or -1 for none */
int kart_alt_sound(int kart, int which);

/* after save_record_kart_time on course, before its record as it was: the
 * new time's place takes the hidden kart's bit (KART_ALT_BITS bit 0), the
 * places below shifting down with theirs. save_data.unk_2c bytes 9 and 10 */
void kart_alt_record(int course, const struct save_kart_record *before);
Bool kart_alt_record_bit(int course, int place);

/* Battle's race voices: per racer, its counters */
struct kart_alt_voices {
    Sint16 first, last, since;
};
/* the place pass for a racer from old to new: the voice to play, 1 (holds
 * 1st) or 2 (holds last), or -1. steps is game_state.steps */
int kart_alt_voice_step(struct kart_alt_voices *v, int old, int new_place, Bool player,
                        Uint32 steps);
/* the voice id of which (0 goal, 1 first, 2 last) for the kart model, the
 * hidden kart where hidden: -1 for none */
int kart_alt_voice_id(int model, Bool hidden, int which);

#endif
