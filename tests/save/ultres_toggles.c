#include <assert.h>
#include <string.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/online/online.h"
#include "system/flags.h"
#include "system/pad.h"
#include "sound/sound.h"
#include "engine/dc/ultimate/toggles_page.h"
struct save_data save_data;
Uint8 game_flags[GAME_FLAGS];
static int state, room = 12;
static Bool host;
int online_lobby_state(void) { return state; }
int online_room_number(void) { return state == ONLINE_LOBBY_ROOM ? room : 0; }
Bool online_hosting(void) { return host; }
Uint32 pad_press_repeat[PAD_PORTS];
Uint32 pad_choose_buttons = PDD_DGT_TA;
Uint32 pad_cancel_buttons = PDD_DGT_TB;
static int last_sound, sends;
static Uint8 sent[128];
Sint8 sound_play(int id, const void *key, Sint8 priority, Sint16 volume)
{ last_sound = id; return 0; }
int online_room_players(void) { return 2; }
void online_send(int kind, const void *bytes, int size)
{ assert(kind == 8); assert(size <= sizeof(sent)); memcpy(sent, bytes, size); ++sends; }
static int calls;
/* toggles_stage.c's resident callbacks (engine/dc/ultimate/super_form.c) */
void ultimate_super_started(void) {}
void ultimate_super_stopping(void) {}
static void started(void) { calls = calls * 10 + 1; }
static void stopping(void) { calls = calls * 10 + 2; }
int main(void)
{
    int t;
    Uint8 packet[TOGGLE_COUNT + 1];
    assert(ULT_EFFECTIVE == 0xa0 && ULT_BLOCK_SIZE == 0xe0);
    memset(&save_data, 0, sizeof(save_data));
    ULT_BLOCK[0xe0] = 0xac;
    ultimate_toggles_save_loaded();
    assert(ULT_BLOCK[0xe0] == 0xac);
    for (t = 0; t < TOGGLE_COUNT; ++t)
        assert(ultimate_toggle_value(t) == ultimate_toggle_info[t].def);
    assert(!ultimate_toggles_tainted());
    assert(ultimate_toggle_set(TOGGLE_HUNT_RADAR, 0));
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 1);
    ultimate_stage_starting();
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 0);
    assert(ultimate_toggles_tainted());
    assert(ultimate_stage_hook_add(started, stopping));
    ultimate_overlay_started();
    ultimate_overlay_started();
    assert(calls == 1);
    ultimate_stage_starting(); /* same installed overlay: do not register twice */
    ultimate_overlay_started();
    assert(calls == 1);
    save_data.stages[1].records[0][0].rings++;
    assert(ultimate_tainted(TAINT_STAGE, 1));
    ultimate_toggles_saving();
    assert(ULT_BLOCK[0x88] & 2);
    ultimate_toggles_menu_entered();
    assert(calls == 12 && ultimate_tainted(TAINT_STAGE, 1));
    assert(ultimate_toggle_set(TOGGLE_HUNT_RADAR, 1));
    ultimate_stage_starting();
    ultimate_overlay_started();
    assert(calls == 12 && !ultimate_toggles_tainted());
    assert(ultimate_tainted(TAINT_STAGE, 1));
    save_data.stages[1].records[0][0].rings++;
    assert(!ultimate_tainted(TAINT_STAGE, 1));
    ultimate_toggles_menu_entered();
    assert(!ultimate_tainted(TAINT_STAGE, 1));
    ULT_BLOCK[ULT_CHOICE + TOGGLE_HUNT_RADAR] = 255;
    ultimate_toggles_latch();
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 1);
    memset(packet, 2, sizeof(packet));
    packet[0] = TOGGLE_COUNT;
    packet[TOGGLE_HUNT_RADAR + 1] = 1;
    state = ONLINE_LOBBY_ROOM;
    ultimate_toggles_room(packet, sizeof(packet));
    assert(!ultimate_toggle_set(TOGGLE_HUNT_RADAR, 1));
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 1);
    ultimate_toggles_latch();
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 0);
    assert(ultimate_toggle_value(TOGGLE_TEXT_SPEED) == 0);
    state = ONLINE_LOBBY_OFF;
    ultimate_toggles_latch();
    assert(ultimate_toggle_value(TOGGLE_HUNT_RADAR) == 1);
    assert(!ULT_BLOCK[5]);
    /* Loading another save must never judge its records as this run's. */
    assert(ultimate_toggle_set(TOGGLE_HUNT_RADAR, 0));
    ultimate_toggles_latch();
    save_data.stages[2].records[0][0].rings++;
    ultimate_toggles_save_loaded();
    assert(!ultimate_tainted(TAINT_STAGE, 2));
    assert(!ultimate_stage_hook_add(started, stopping));
    ultimate_stage_starting();
    for (t = 0; t < 8; ++t) assert(ultimate_stage_hook_add(started, stopping));
    assert(!ultimate_stage_hook_add(started, stopping));
    ultimate_overlay_stopping();
    /* A pending stage must survive the old menu overlay's exit. */
    ultimate_stage_starting();
    ultimate_overlay_stopping();
    assert(ultimate_stage_hook_add(started, stopping));
    ultimate_overlay_started();
    ultimate_overlay_stopping();
    state = ONLINE_LOBBY_ROOM; host = TRUE;
    ultimate_toggles_poll();
    assert(sends == 1 && sent[0] == ONLINE_EVENT_TOGGLES && sent[1] == 0);
    assert(sent[2] == TOGGLE_COUNT);
    ultimate_toggles_poll();
    assert(sends == 1);
    assert(ultimate_toggle_set(TOGGLE_HUNT_RADAR, 1));
    ultimate_toggles_poll();
    assert(sends == 2);
    state = ONLINE_LOBBY_OFF; host = FALSE;
    ultimate_toggles_poll();
    ultimate_page_open();
    pad_press_repeat[0] = PDD_DGT_KR;
    assert(ultimate_page_step() == 0); /* fade gates input */
    for (t = 0; t < 31; ++t) ultimate_page_animate();
    assert(ultimate_page_step() == 1);
    assert(ultimate_toggle_live(TOGGLE_OMOCHAO) == 1);
    assert(ultimate_toggle_value(TOGGLE_OMOCHAO) == 0);
    pad_press_repeat[0] = PDD_DGT_KU;
    ultimate_page_step();
    assert(ultimate_page_view()->cursor == ultimate_page_view()->count - 1);
    assert(ultimate_page_view()->top > 0);
    pad_press_repeat[0] = pad_cancel_buttons;
    assert(ultimate_page_step() == -1);
    assert(!ultimate_page_shown());
    assert(ultimate_toggle_value(TOGGLE_OMOCHAO) == 1);
    return 0;
}
