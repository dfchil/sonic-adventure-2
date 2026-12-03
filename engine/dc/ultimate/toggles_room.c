#include <string.h>
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/online/online.h"
/* Called directly alongside the existing leaderboard poll hook. */
void ultimate_toggles_poll(void)
{
    static Uint8 last[TOGGLE_COUNT + 3];
    static int room, players;
    Uint8 bytes[TOGGLE_COUNT + 3];
    int i, current = online_room_number();
    if (!online_hosting()) {
        room = 0;
        if (online_lobby_state() != ONLINE_LOBBY_ROOM) {
            ultimate_toggles_room_clear();
        }
        return;
    }
    bytes[0] = ONLINE_EVENT_TOGGLES;
    bytes[1] = 0;
    bytes[2] = TOGGLE_COUNT;
    for (i = 0; i < TOGGLE_COUNT; ++i) {
        bytes[3 + i] = ultimate_toggle_live(i) + 1;
    }
    if (room != current || players != online_room_players() ||
        memcmp(last, bytes, sizeof(bytes))) {
        online_send(8, bytes, sizeof(bytes));
        memcpy(last, bytes, sizeof(bytes));
        room = current;
        players = online_room_players();
    }
}
