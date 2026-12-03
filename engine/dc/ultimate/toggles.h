/* Stable VMU positions: append ids, never reorder. NONMATCHING only. */
#ifndef ULTIMATE_TOGGLES_H
#define ULTIMATE_TOGGLES_H
#include <sg_xpt.h>
#include "save/save.h"
enum ultimate_toggle {
    TOGGLE_OMOCHAO,
    TOGGLE_TEXT_SPEED,
    TOGGLE_ALL_UPGRADES,
    TOGGLE_ALL_STAGES,
    TOGGLE_LIVES,
    TOGGLE_STORY_TIMER,
    TOGGLE_QUICK_RESTART,
    TOGGLE_COSTUME,
    TOGGLE_HUNT_RADAR,
    TOGGLE_CHAO_DEATH,
    TOGGLE_CHAO_GROWTH,
    TOGGLE_CHAO_LIFESPAN,
    TOGGLE_SUPER_FORM,
    /* player toggles (HANDOFF_toggles_player.md; player_toggles.h) */
    TOGGLE_CHARACTER_SELECT,
    TOGGLE_LIGHT_DASH_BUTTON,
    TOGGLE_FAST_MECHS,
    TOGGLE_FULL_STORY,
    TOGGLE_COUNT
};
/* values: TOGGLE_HUNT_RADAR; TOGGLE_CHAO_DEATH. CHAO_GROWTH and CHAO_LIFESPAN
 * hold the multiplier's shift (x1 << value) */
enum { HUNT_RADAR_ORIGINAL, HUNT_RADAR_ALL_PIECES };
enum { CHAO_DEATH_NORMAL, CHAO_DEATH_ALWAYS_REBORN, CHAO_DEATH_NEVER };
enum ultimate_toggle_class { TOGGLE_LOCAL, TOGGLE_COSMETIC, TOGGLE_GAMEPLAY };
enum ultimate_unlock {
    UNLOCK_ALWAYS,
    UNLOCK_LAST_STORY,
    UNLOCK_ANY_RANKED,
    UNLOCK_CHAO_ENTERED
};
enum ultimate_taint { TAINT_STAGE, TAINT_CART, TAINT_KART, TAINT_BOSS };
#define ULT_BLOCK ((Uint8 *)save_data.unk_1f4c)
#define ULT_CHOICE 0x08
#define ULT_ROOM 0x48
#define ULT_EFFECTIVE 0xa0
#define ULT_BLOCK_SIZE 0xe0
struct ultimate_toggle_info {
    Uint8 values, def, cls, unlock, stage_blob;
};
extern const struct ultimate_toggle_info ultimate_toggle_info[TOGGLE_COUNT];
Sint32 ultimate_toggle_value(enum ultimate_toggle t);
Bool ultimate_toggle_on(enum ultimate_toggle t);
Sint32 ultimate_toggle_live(enum ultimate_toggle t);
Bool ultimate_toggle_set(enum ultimate_toggle t, Sint32 value);
Bool ultimate_toggle_unlocked(enum ultimate_toggle t);
Bool ultimate_toggle_host(enum ultimate_toggle t);
/* Run-latched: any GAMEPLAY value differs from its default. */
Bool ultimate_toggles_tainted(void);
Bool ultimate_tainted(enum ultimate_taint kind, int index);
void ultimate_toggles_latch(void);
void ultimate_toggles_save_loaded(void);
void ultimate_toggles_saving(void);
void ultimate_toggles_menu_entered(void);
void ultimate_toggles_room(const Uint8 *bytes, int size);
void ultimate_toggles_room_clear(void);
void ultimate_toggles_poll(void);
void ultimate_stage_starting(void);
void ultimate_overlay_started(void);
void ultimate_overlay_stopping(void);
Bool ultimate_stage_hook_add(void (*started)(void), void (*stopping)(void));
#endif
