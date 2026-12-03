/* UTG1 owns save bytes 0..0xdf; no shared structure changes. */
#include <string.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/online/online.h"
#include "system/flags.h"
#include "system/sequence.h"
#include "player/player.h"

typedef char toggle_ids_fit[(TOGGLE_COUNT <= 64) ? 1 : -1];
typedef char toggle_block_layout[(ULT_EFFECTIVE + 64 == ULT_BLOCK_SIZE &&
                                  ULT_BLOCK_SIZE <= sizeof(save_data.unk_1f4c))
                                     ? 1
                                     : -1];
const struct ultimate_toggle_info ultimate_toggle_info[TOGGLE_COUNT] = {
    {2, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 0},
    {2, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 0},
    {2, 0, TOGGLE_LOCAL, UNLOCK_LAST_STORY, 0},
    {2, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 0},
    {3, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 0},
    {2, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 1},
    {2, 0, TOGGLE_LOCAL, UNLOCK_ALWAYS, 1},
    {3, 0, TOGGLE_COSMETIC, UNLOCK_ANY_RANKED, 0},
    {2, 1, TOGGLE_GAMEPLAY, UNLOCK_ALWAYS, 0},
    {3, 0, TOGGLE_LOCAL, UNLOCK_CHAO_ENTERED, 0},
    {3, 0, TOGGLE_LOCAL, UNLOCK_CHAO_ENTERED, 0},
    {3, 0, TOGGLE_LOCAL, UNLOCK_CHAO_ENTERED, 0},
    {3, 0, TOGGLE_GAMEPLAY, UNLOCK_LAST_STORY, 0},
    {2, 0, TOGGLE_GAMEPLAY, UNLOCK_ALWAYS, 0},
    {2, 0, TOGGLE_COSMETIC, UNLOCK_ALWAYS, 0},
    {3, 0, TOGGLE_GAMEPLAY, UNLOCK_ALWAYS, 0},
    {2, 0, TOGGLE_COSMETIC, UNLOCK_ALWAYS, 0}};
/* Room identity never comes from the VMU. */
static Bool room_received;
static Uint8 room_values[64];
static int room_number;
static Bool valid(int t)
{
    return t >= 0 && t < TOGGLE_COUNT;
}
static void ensure(void)
{
    if (memcmp(ULT_BLOCK, "UTG1", 4) || ULT_BLOCK[4] != 1) {
        memset(ULT_BLOCK, 0, ULT_BLOCK_SIZE);
        memcpy(ULT_BLOCK, "UTG1", 4);
        ULT_BLOCK[4] = 1;
    }
}
void ultimate_toggles_room_clear(void)
{
    room_received = FALSE;
    room_number = 0;
    ULT_BLOCK[5] = 0;
}
Bool ultimate_toggle_host(enum ultimate_toggle t)
{
    return valid(t) && online_lobby_state() == ONLINE_LOBBY_ROOM &&
           !online_hosting() && ultimate_toggle_info[t].cls == TOGGLE_GAMEPLAY;
}
Sint32 ultimate_toggle_live(enum ultimate_toggle t)
{
    Uint8 byte;
    if (!valid(t)) {
        return 0;
    }
    ensure();
    byte = ULT_BLOCK[ULT_CHOICE + t];
    if (ultimate_toggle_host(t)) {
        byte = room_received && room_number == online_room_number()
                   ? room_values[t]
                   : 0;
    }
    return byte && byte <= ultimate_toggle_info[t].values
               ? byte - 1
               : ultimate_toggle_info[t].def;
}
Sint32 ultimate_toggle_value(enum ultimate_toggle t)
{
    return valid(t) ? ULT_BLOCK[ULT_EFFECTIVE + t] : 0;
}
Bool ultimate_toggle_on(enum ultimate_toggle t)
{
    return ultimate_toggle_value(t) != 0;
}
Bool ultimate_toggle_set(enum ultimate_toggle t, Sint32 value)
{
    if (!valid(t) || value < 0 || value >= ultimate_toggle_info[t].values ||
        ultimate_toggle_host(t) || !ultimate_toggle_unlocked(t)) {
        return FALSE;
    }
    ensure();
    ULT_BLOCK[ULT_CHOICE + t] =
        value == ultimate_toggle_info[t].def ? 0 : value + 1;
    return TRUE;
}
Bool ultimate_toggle_unlocked(enum ultimate_toggle t)
{
    int i;
    if (!valid(t)) {
        return FALSE;
    }
    switch (ultimate_toggle_info[t].unlock) {
    case UNLOCK_LAST_STORY:
        return save_data.awards[SAVE_AWARD_LAST_STORY] != 0;
    case UNLOCK_ANY_RANKED:
        for (i = 1; i <= 6; ++i) {
            if (game_flags[FLAG_RANKED(i)]) {
                return TRUE;
            }
        }
        return FALSE;
    case UNLOCK_CHAO_ENTERED:
        return SAVE_CHAO_ENTERED != 0;
    default:
        return TRUE;
    }
}
void ultimate_toggles_room(const Uint8 *bytes, int size)
{
    int count;
    if (!bytes || size < 1 || online_hosting() ||
        online_lobby_state() != ONLINE_LOBBY_ROOM) {
        return;
    }
    count = bytes[0];
    if (count > 64 || size != count + 1) {
        return;
    }
    memset(room_values, 0, sizeof(room_values));
    memcpy(room_values, bytes + 1, count);
    room_received = TRUE;
    room_number = online_room_number();
}
/* taint.c judges the preceding run before replacing its latch. */
void ultimate_taint_judge(void);
void ultimate_taint_snapshot(void);
void ultimate_toggles_latch(void)
{
    int t;
    ensure();
    ultimate_taint_judge();
    if (online_lobby_state() != ONLINE_LOBBY_ROOM || online_hosting() ||
        room_number != online_room_number()) {
        ultimate_toggles_room_clear();
    }
    ULT_BLOCK[5] = room_received;
    memcpy(ULT_BLOCK + ULT_ROOM, room_values, 64);
    ULT_BLOCK[0x8f] = 0;
    for (t = 0; t < TOGGLE_COUNT; ++t) {
        int value = ultimate_toggle_live(t);
        ULT_BLOCK[ULT_EFFECTIVE + t] = value;
        if (ultimate_toggle_info[t].cls == TOGGLE_GAMEPLAY &&
            value != ultimate_toggle_info[t].def) {
            ULT_BLOCK[0x8f] = 1;
        }
    }
    ultimate_taint_snapshot();
}
Bool ultimate_toggles_tainted(void)
{
    return ULT_BLOCK[0x8f] != 0;
}
void ultimate_toggles_saving(void)
{
    ensure();
    ultimate_taint_judge();
    ultimate_taint_snapshot();
}
void ultimate_toggles_save_loaded(void)
{
    ensure();
    ULT_BLOCK[0x8f] = 0;
    ultimate_taint_snapshot();
    ultimate_toggles_latch();
}
void ultimate_stage_reset(void);
void ultimate_toggles_menu_entered(void)
{
    ultimate_stage_reset();
    ultimate_toggles_latch();
}
