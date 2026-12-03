#ifdef NONMATCHING
/* the toggles and super form, on this side alone */
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/super_form.h"
#endif
/* online play (online.h). the session runs the link and the network core,
 * sends this console's player 15 times a second, and plays each remote
 * player in slot 1 as the official rival of the stage's character, fed the
 * remote's own stick and buttons and pulled to where the remote says it is
 * (PORTS.md#online) */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/online/link.h"
#include "engine/dc/online/netcore.h"
#include "engine/dc/online/online.h"
#include "engine/dc/port.h"
#include "player/eggman.h"
#include "player/knuckles.h"
#include "player/player.h"
#include "player/sonic.h"
#include "player/tails.h"
#include "player/walker.h"
#include "stage/stage.h"
#include "system/game_state.h"
#include "save/save.h"
#include "system/pad.h"
#include "system/task.h"

/* the server make dc names with ONLINE_HOST and ONLINE_PORT */
#ifndef ONLINE_HOST
#define ONLINE_HOST "127.0.0.1"
#endif
#ifndef ONLINE_PORT
#define ONLINE_PORT 15880
#endif
#ifdef PORT_DEV
/* the server's name, which a test route may overwrite before it connects:
 * in Flycast, 127.0.0.1 is the console itself, and the host is its LAN
 * address (~/.local/state/sa2-ultimate/tools/lb_route.py) */
char online_host[64] = ONLINE_HOST;
#define SERVER_HOST online_host
#else
#define SERVER_HOST ONLINE_HOST
#endif

#define GAME_SA2 2
/* this console's state goes out every SEND_FRAMES frames: 30 a second */
#define SEND_FRAMES 2
/* a remote's state older than this many frames counts as gone */
#define STALE_FRAMES 180
/* the slot a remote player takes */
#define REMOTE_SLOT 1
/* a remote with no state for this place this long is taken away */
#define GONE_FRAMES 30
/* the frames a remote's motion is carried on past its last state */
#define AHEAD_FRAMES 4
/* a correction past this distance is a jump, taken at once. a nearer one
 * fades by FADE each frame */
#define SNAP_DISTANCE 120.0F
#define FADE 0.7F
/* a step past this a frame is a teleport, not motion */
#define MOST_SPEED 40.0F
/* the task level that runs after pad_scan and before the players */
#define CONTROL_LEVEL 0

/* what each console sends of its player, 30 times a second: where it is
 * and how it moves, its pose, and its pad for what it touches */
struct online_state {
    Uint16 stage;
    Uint8 character;
    Uint8 pushed;
    Float pos[3];
    Float vel[3]; /* a frame's move */
    Uint16 ang[3];
    Sint16 anim; /* the animation playing, by its number */
    Float anim_frame;
    Uint16 stick_ang;
    Uint16 unused; /* bit 0: the player is super (TOGGLE_SUPER_FORM) */
    Float stroke;
    Uint32 on;
    Uint32 press; /* every button pressed since the last state */
};

Uint32 online_remote_slots;
/* what the session met, for a debugger: control steps, steps with a peer
 * to show, fresh states applied, snaps, and the last squared distance */
struct {
    Uint32 steps, shown, fresh, snaps;
    Float far;
} online_debug;

static struct netcore net;
static Bool running;
static Bool started;
static Uint32 frames;
static Uint32 presses;
static struct task *control;
static struct task *pose;
/* the remote's shown place is its state carried on, plus a correction that
 * fades */
static NJS_POINT3 correction;
static NJS_POINT3 last_sent;
static Bool sent_before;
/* the remote in REMOTE_SLOT: its wire slot, and the count of its states
 * the control task has applied */
static int remote_wire;
static Uint32 remote_applied;
static Uint32 remote_last_on;
/* frames REMOTE_SLOT's remote has had no state for this place */
static Uint32 remote_gone;
static char status[32];
/* the chord's session joins a room by itself. the lobby's waits to be
 * asked */
static Bool chord_session;
/* the stage this console announced as host, or -1 */
static Sint32 announced = -1;
static Bool announce_held;
/* a start to follow */
static Bool start_waiting;
static Sint32 start_stage, start_character;
/* each wire slot's cleared stages, and this console's */
#define UNLOCK_BYTES ((STAGE_CHAO + 8) / 8)
static Uint8 unlocks[NETCORE_SLOTS][UNLOCK_BYTES];
static Uint8 last_phase;

static void on_event(void *context, int slot, int event, const uint8_t *bytes,
                     int size);
static void on_peer(void *context, int slot, int present);
static void on_frame(void *context, int kind, const uint8_t *bytes, int size);

static const struct netcore_events events = {on_event, NULL, on_peer,
                                             NULL,     NULL, on_frame};

/* the leaderboard's (engine/dc/ultimate/lboard): its frames, and a step
 * each frame the session is in the lobby or a room */
void (*online_frame_hook)(int kind, const Uint8 *bytes, int size);
void (*online_poll_hook)(void);

static void on_frame(void *context, int kind, const uint8_t *bytes, int size)
{
    (void)context;
    if (online_frame_hook != NULL) {
        online_frame_hook(kind, bytes, size);
    }
}

Bool online_leaderboards_ready(void)
{
    return running && online_link.phase == LINK_UP &&
           (net.phase == NETCORE_LOBBY || net.phase == NETCORE_ROOM) &&
           (net.features & NETCORE_FEATURE_LEADERBOARDS) != 0;
}

void online_send(int kind, const void *bytes, int size)
{
    if (running) {
        netcore_send(&net, kind, bytes, size);
    }
}

Bool online_running(void)
{
    return running;
}

static Bool playing(void)
{
    return stage_get_mode() == STAGE_PLAY && !game_state.two_players;
}

/* a remote shows as the character it plays */
static void create_remote(int character, int slot)
{
    switch (character) {
    case PLAYER_SONIC:
        sonic_create(slot);
        break;
    case PLAYER_SHADOW:
        shadow_create(slot);
        break;
    case PLAYER_KNUCKLES:
        knuckles_create(slot);
        break;
    case PLAYER_ROUGE:
        rouge_create(slot);
        break;
    case PLAYER_TAILS:
        tails_create(slot);
        break;
    case PLAYER_EGGMAN:
        eggman_create(slot);
        break;
    case PLAYER_TAILS_MECH:
        walker_create_tails(slot);
        break;
    case PLAYER_EGGMAN_MECH:
        walker_create_eggman(slot);
        break;
    default:
        break;
    }
}

Sint32 online_garden_area = -1;

/* where this console's player is, as a state names it: the stage, and in
 * Chao World the area in the high byte, so players in different gardens
 * don't see each other */
static Uint16 place(void)
{
    Sint32 stage = stage_current_id();

    if (stage == STAGE_CHAO && online_garden_area >= 0) {
        return (Uint16)(stage | (((online_garden_area + 1) & 0xff) << 8));
    }
    return (Uint16)stage;
}

/* the peer to show, by its wire slot: the first one present whose latest
 * state is fresh and on this stage, or 0 */
static int remote_peer(void)
{
    int i;

    for (i = 1; i < NETCORE_SLOTS; i++) {
        const struct netcore_peer *peer = &net.peers[i];
        const struct online_state *state =
            (const struct online_state *)peer->state;

        if (i != net.slot && peer->present && peer->states > 0 &&
            peer->state_age < STALE_FRAMES &&
            peer->state_size == sizeof(struct online_state) &&
            state->stage == place()) {
            return i;
        }
    }
    return 0;
}

/* feed REMOTE_SLOT the remote's stick and buttons. a state's presses count
 * once, on the step that first sees it */
static void apply_pad(const struct online_state *state, Bool fresh)
{
    PDS_PERIPHERAL *pad = &player_pad_records[REMOTE_SLOT];
    Uint32 press = fresh ? state->press : 0;

    pad->old = remote_last_on;
    pad->on = state->on | press;
    pad->off = ~pad->on;
    pad->press = press;
    pad->release = remote_last_on & ~pad->on;
    remote_last_on = pad->on;
    pad_sticks[REMOTE_SLOT].ang = state->stick_ang;
    pad_sticks[REMOTE_SLOT].stroke = state->stroke;
    pad_stick_pushed[REMOTE_SLOT] = (Sint8)(fresh && state->pushed);
    pad_jump_held[REMOTE_SLOT] = (pad->on & pad_jump_buttons) != 0;
    pad_jump_pressed[REMOTE_SLOT] = (press & pad_jump_buttons) != 0;
    pad_jump_released[REMOTE_SLOT] = (pad->release & pad_jump_buttons) != 0;
    pad_jump_off[REMOTE_SLOT] = 1;
    pad_action_held[REMOTE_SLOT] = (pad->on & pad_action_buttons) != 0;
    pad_action_pressed[REMOTE_SLOT] = (press & pad_action_buttons) != 0;
    pad_action_released[REMOTE_SLOT] = (pad->release & pad_action_buttons) != 0;
    pad_action_off[REMOTE_SLOT] = 1;
}

/* where the remote is now by its state, carried on its motion */
static void predicted(const struct online_state *state, int age, NJS_POINT3 *at)
{
    Float ahead = (Float)(age < AHEAD_FRAMES ? age : AHEAD_FRAMES);

    at->x = state->pos[0] + state->vel[0] * ahead;
    at->y = state->pos[1] + state->vel[1] * ahead;
    at->z = state->pos[2] + state->vel[2] * ahead;
}

/* a fresh state: what the remote showed, less where the state puts it, is
 * the correction that fades from here */
static void apply_place(const struct online_state *state)
{
    struct task_work *work = player_work[REMOTE_SLOT];
    NJS_POINT3 at;
    Float far;

    predicted(state, 0, &at);
    correction.x = work->pos.x - at.x;
    correction.y = work->pos.y - at.y;
    correction.z = work->pos.z - at.z;
    far = correction.x * correction.x + correction.y * correction.y +
          correction.z * correction.z;
    online_debug.far = far;
    if (far > SNAP_DISTANCE * SNAP_DISTANCE) {
        online_debug.snaps++;
        correction.x = correction.y = correction.z = 0.0F;
    }
}

/* after the remote's own step: place and pose it as its console shows it */
static void pose_step(struct task *task)
{
    const struct netcore_peer *peer;
    const struct online_state *state;
    struct task_work *work = player_work[REMOTE_SLOT];
    struct player *record = player_records[REMOTE_SLOT];
    NJS_POINT3 at;

    (void)task;
    if (remote_wire == 0 || work == NULL || record == NULL ||
        !ONLINE_REMOTE(REMOTE_SLOT)) {
        return;
    }
    peer = &net.peers[remote_wire];
    state = (const struct online_state *)peer->state;
    if (peer->state_size != sizeof(struct online_state)) {
        return;
    }
    predicted(state, peer->state_age, &at);
    correction.x *= FADE;
    correction.y *= FADE;
    correction.z *= FADE;
    work->pos.x = at.x + correction.x;
    work->pos.y = at.y + correction.y;
    work->pos.z = at.z + correction.z;
    work->ang.x = state->ang[0];
    work->ang.y = state->ang[1];
    work->ang.z = state->ang[2];
    if (state->anim >= 0) {
        record->anim.current = state->anim;
        record->anim.next = state->anim;
        record->anim.last = state->anim;
        record->anim.mode = PLAYER_ANIM_DRIVEN;
        record->anim.flags = 0;
        record->anim.frame = state->anim_frame;
    }
}

static void pose_destroy(struct task *task)
{
    (void)task;
    pose = NULL;
}

static void control_step(struct task *task)
{
    int wire = remote_peer();
    const struct netcore_peer *peer;
    const struct online_state *state;
    Bool fresh;

    (void)task;
    online_debug.steps++;
    if (ONLINE_REMOTE(REMOTE_SLOT) && player_tasks[REMOTE_SLOT] == NULL) {
        /* the remote's player task is gone: the slot is free again */
        online_remote_slots &= ~(1U << REMOTE_SLOT);
        remote_wire = 0;
        ultimate_super_remote = 0;
    }
    if (!playing()) {
        return;
    }
    if (wire == 0 || (ONLINE_REMOTE(REMOTE_SLOT) && remote_wire != wire)) {
        /* the remote left this place, went quiet or left the room: after
         * GONE_FRAMES its puppet goes, and comes back when it does */
        ultimate_super_remote = 0;
        if (ONLINE_REMOTE(REMOTE_SLOT) && ++remote_gone == GONE_FRAMES) {
            if (pose != NULL) {
                task_kill(pose);
            }
            if (player_tasks[REMOTE_SLOT] != NULL) {
                task_kill(player_tasks[REMOTE_SLOT]);
            }
        }
        return;
    }
    remote_gone = 0;
    online_debug.shown++;
    peer = &net.peers[wire];
    state = (const struct online_state *)peer->state;
    if (player_tasks[REMOTE_SLOT] == NULL) {
        create_remote(state->character, REMOTE_SLOT);
        if (player_tasks[REMOTE_SLOT] == NULL) {
            return;
        }
        /* after the remote in its level, so its pose is the last word */
        if (pose == NULL) {
            pose = task_create(0, PLAYER_LEVEL, pose_step, "online pose");
            if (pose != NULL) {
                pose->destructor = pose_destroy;
            }
        }
        correction.x = correction.y = correction.z = 0.0F;
        pad_disable_player(REMOTE_SLOT);
        online_remote_slots |= 1U << REMOTE_SLOT;
        player_work[REMOTE_SLOT]->pos.x = state->pos[0];
        player_work[REMOTE_SLOT]->pos.y = state->pos[1];
        player_work[REMOTE_SLOT]->pos.z = state->pos[2];
        player_work[REMOTE_SLOT]->ang.y = state->ang[1];
        remote_wire = wire;
        remote_applied = peer->states;
        remote_last_on = 0;
    }
    if (!ONLINE_REMOTE(REMOTE_SLOT) || remote_wire != wire) {
        return;
    }
    fresh = peer->states != remote_applied;
    remote_applied = peer->states;
    apply_pad(state, fresh);
    ultimate_super_remote = (Uint8)(state->unused & 1);
    if (fresh) {
        online_debug.fresh++;
        apply_place(state);
    }
}

static void control_destroy(struct task *task)
{
    (void)task;
    control = NULL;
    online_remote_slots = 0;
    remote_wire = 0;
    remote_gone = 0;
    ultimate_super_remote = 0;
}

static void send_state(void)
{
    struct online_state state;
    struct task_work *work = player_work[0];
    const struct player *record = player_records[0];
    int i;

    if (work == NULL || record == NULL) {
        return;
    }
    memset(&state, 0, sizeof(state));
    state.stage = place();
    state.character = (Uint8)player_character(0);
    state.pos[0] = work->pos.x;
    state.pos[1] = work->pos.y;
    state.pos[2] = work->pos.z;
    if (sent_before) {
        state.vel[0] = (work->pos.x - last_sent.x) / SEND_FRAMES;
        state.vel[1] = (work->pos.y - last_sent.y) / SEND_FRAMES;
        state.vel[2] = (work->pos.z - last_sent.z) / SEND_FRAMES;
        for (i = 0; i < 3; i++) {
            if (state.vel[i] > MOST_SPEED || state.vel[i] < -MOST_SPEED) {
                state.vel[0] = state.vel[1] = state.vel[2] = 0.0F;
                break;
            }
        }
    }
    last_sent = work->pos;
    sent_before = TRUE;
    state.ang[0] = (Uint16)work->ang.x;
    state.ang[1] = (Uint16)work->ang.y;
    state.ang[2] = (Uint16)work->ang.z;
    state.anim = record->anim.current;
    state.anim_frame =
        record->anim.mode == PLAYER_ANIM_BLEND ? 0.0F : record->anim.frame;
    state.stick_ang = (Uint16)pad_sticks[0].ang;
    state.stroke = pad_sticks[0].stroke;
    state.pushed = (Uint8)pad_stick_pushed[0];
    state.on = player_pad_records[0].on;
    state.press = presses;
    state.unused = (Uint16)(ultimate_super_bits & 1);
    presses = 0;
    netcore_state(&net, &state, sizeof(state));
}

static void on_event(void *context, int slot, int event, const uint8_t *bytes,
                     int size)
{
    Uint16 stage;

    (void)context;
    if (event == ONLINE_EVENT_TOGGLES && slot == net.host_slot) {
        ultimate_toggles_room(bytes, size);
        return;
    }
    if (event == ONLINE_EVENT_START && size >= 3) {
        memcpy(&stage, bytes, sizeof(stage));
        start_stage = stage;
        start_character = bytes[2];
        start_waiting = TRUE;
        return;
    }
    if (event == ONLINE_EVENT_UNLOCKS && slot > 0 && slot < NETCORE_SLOTS) {
        memset(unlocks[slot], 0, UNLOCK_BYTES);
        memcpy(unlocks[slot], bytes,
               (size_t)(size < UNLOCK_BYTES ? size : UNLOCK_BYTES));
        return;
    }
    if (event == ONLINE_EVENT_CLEAR && size >= 2) {
        memcpy(&stage, bytes, sizeof(stage));
        /* one player's clear is everyone's */
        if (stage == (Uint16)stage_current_id() && playing() &&
            !game_state.cleared) {
            stage_clear(0);
        }
    }
}

static void send_unlocks(void)
{
    Uint8 bytes[UNLOCK_BYTES];
    int stage;

    memset(bytes, 0, sizeof(bytes));
    for (stage = 0; stage < STAGE_CHAO && stage < SAVE_STAGES; stage++) {
        if (save_data.stages[stage].ranks[MISSION_FIRST]) {
            bytes[stage >> 3] |= (Uint8)(1U << (stage & 7));
        }
    }
    /* Chao World's bit: open once this save has been there, as the stage
     * select's Chao World cell is */
    if (SAVE_CHAO_ENTERED) {
        bytes[STAGE_CHAO >> 3] |= (Uint8)(1U << (STAGE_CHAO & 7));
    }
    netcore_event(&net, ONLINE_EVENT_UNLOCKS, bytes, sizeof(bytes));
}

static void on_peer(void *context, int slot, int present)
{
    (void)context;
    if (slot > 0 && slot < NETCORE_SLOTS) {
        memset(unlocks[slot], 0, UNLOCK_BYTES);
    }
    /* a newcomer hears what this console has cleared */
    if (present) {
        send_unlocks();
    }
}

void online_cleared(int rank)
{
    Uint8 bytes[3];
    Uint16 stage = (Uint16)stage_current_id();

    if (!running || net.phase != NETCORE_ROOM) {
        return;
    }
    memcpy(bytes, &stage, sizeof(stage));
    bytes[2] = (Uint8)rank;
    netcore_event(&net, ONLINE_EVENT_CLEAR, bytes, sizeof(bytes));
}

void online_connect(void)
{
    if (!running) {
        online_toggle();
    }
    chord_session = FALSE;
}

void online_disconnect(void)
{
    ultimate_toggles_room_clear();
    if (running) {
        online_toggle();
    }
}

int online_lobby_state(void)
{
    if (!running) {
        return ONLINE_LOBBY_OFF;
    }
    if (online_link.phase == LINK_FAILED || net.phase == NETCORE_FAILED) {
        return ONLINE_LOBBY_FAILED;
    }
    if (online_link.phase != LINK_UP || net.phase == NETCORE_OFF ||
        net.phase == NETCORE_HELLO) {
        return ONLINE_LOBBY_CONNECTING;
    }
    return net.phase == NETCORE_ROOM ? ONLINE_LOBBY_ROOM : ONLINE_LOBBY_LOBBY;
}

void online_quick(void)
{
    netcore_quick(&net);
}

void online_host_room(void)
{
    netcore_host(&net, NETCORE_SLOTS - 1, 1);
}

void online_join(int room)
{
    netcore_join(&net, room);
}

void online_leave(void)
{
    ultimate_toggles_room_clear();
    netcore_leave(&net);
}

void online_list(void)
{
    netcore_list(&net);
}

int online_rooms(struct online_room *rooms, int most)
{
    int count = 0;
    int i;

    for (i = 0; i < net.room_count && count < most; i++) {
        if (net.rooms[i].game != GAME_SA2) {
            continue;
        }
        rooms[count].number = net.rooms[i].number;
        rooms[count].players = net.rooms[i].players;
        rooms[count].most = net.rooms[i].most;
        rooms[count].host = net.rooms[i].host;
        count++;
    }
    return count;
}

int online_room_number(void)
{
    return net.phase == NETCORE_ROOM ? net.room : 0;
}

int online_room_players(void)
{
    int players = 1;
    int i;

    for (i = 1; i < NETCORE_SLOTS; i++) {
        players += i != net.slot && net.peers[i].present;
    }
    return players;
}

Bool online_hosting(void)
{
    return net.phase == NETCORE_ROOM && netcore_is_host(&net);
}

Bool online_take_start(Sint32 *stage, Sint32 *character)
{
    if (!start_waiting || net.phase != NETCORE_ROOM) {
        return FALSE;
    }
    start_waiting = FALSE;
    *stage = start_stage;
    *character = start_character;
    return TRUE;
}

static Bool room_game;

void online_mark_room_game(Bool on)
{
    room_game = on;
}

Bool online_room_game(void)
{
    return room_game && net.phase == NETCORE_ROOM;
}

Bool online_stage_unlocked(int stage)
{
    int i;

    if (stage < 0 || stage > STAGE_CHAO || net.phase != NETCORE_ROOM) {
        return FALSE;
    }
    for (i = 1; i < NETCORE_SLOTS; i++) {
        if (net.peers[i].present &&
            (unlocks[i][stage >> 3] >> (stage & 7)) & 1) {
            return TRUE;
        }
    }
    return FALSE;
}

static void send_start(Sint32 stage_id, int character)
{
    Uint8 bytes[3];
    Uint16 stage = (Uint16)stage_id;

    announced = stage_id;
    memcpy(bytes, &stage, sizeof(stage));
    bytes[2] = (Uint8)character;
    ultimate_toggles_poll(); /* rules precede the start on the reliable stream
                              */
    netcore_event(&net, ONLINE_EVENT_START, bytes, sizeof(bytes));
}

void online_start_all(int stage, int character)
{
    if (online_hosting()) {
        send_start(stage, character);
        announce_held = TRUE;
    }
}

/* the host's game started a stage: everyone in the room follows */
static void announce(void)
{
    if (player_work[0] == NULL) {
        /* between stages, unless the menus just announced the next */
        if (!announce_held) {
            announced = -1;
        }
        return;
    }
    announce_held = FALSE;
    if (!online_hosting()) {
        return;
    }
    if (!playing() || announced == stage_current_id()) {
        return;
    }
    send_start(stage_current_id(), player_character(0));
}

void online_toggle(void)
{
    if (running) {
        running = FALSE;
        link_stop();
        net.phase = NETCORE_OFF;
        return;
    }
    running = TRUE;
    started = TRUE;
    chord_session = TRUE;
    announced = -1;
    start_waiting = FALSE;
    last_phase = NETCORE_OFF;
    memset(unlocks, 0, sizeof(unlocks));
    memset(&net, 0, sizeof(net));
    link_start(SERVER_HOST, ONLINE_PORT);
}

const char *online_status(void)
{
    int players = 1;
    int i;

    if (!running) {
        return started ? "ONLINE OFF" : NULL;
    }
    switch (online_link.phase) {
    case LINK_DIALING:
        return online_link.device == LINK_SERIAL ? "ONLINE SERIAL DIALING"
                                                 : "ONLINE DIALING";
    case LINK_LAN:
    case LINK_RESOLVING:
    case LINK_CONNECTING:
        return "ONLINE CONNECTING";
    case LINK_FAILED:
        return online_link.reason;
    case LINK_UP:
        break;
    default:
        return "ONLINE";
    }
    if (net.phase != NETCORE_ROOM) {
        return net.phase == NETCORE_FAILED ? "SERVER REFUSED"
                                           : "ONLINE JOINING";
    }
    for (i = 1; i < NETCORE_SLOTS; i++) {
        players += net.peers[i].present;
    }
    status[0] = 0;
    strcpy(status, "ONLINE ROOM  PLAYERS ");
    status[strlen(status)] = (char)('0' + players);
    status[strlen("ONLINE ROOM  PLAYERS ") + 1] = 0;
    return status;
}

void online_frame(void)
{
    if (!running) {
        ultimate_toggles_room_clear();
        return;
    }
    presses |= player_pad_records[0].press;
    link_step();
    if (online_link.phase == LINK_UP && net.phase == NETCORE_OFF) {
        netcore_start(&net, &link_stream, &events, GAME_SA2, "SA2");
    }
    if (net.phase == NETCORE_OFF) {
        ultimate_toggles_room_clear();
        return;
    }
    netcore_poll(&net);
    {
        Uint8 gram[80];
        int size;

        while ((size = link_datagram_take(gram, sizeof(gram))) > 0) {
            netcore_datagram(&net, gram, size);
        }
    }
    if (net.phase == NETCORE_ROOM && last_phase != NETCORE_ROOM) {
        send_unlocks();
    }
    last_phase = (Uint8)net.phase;
    if (chord_session && net.phase == NETCORE_LOBBY && net.room == 0 &&
        !net.refused) {
        netcore_quick(&net);
        net.refused = 0xff; /* asked once: JOINED or REFUSED answers */
    }
    ultimate_toggles_poll();
    if (online_poll_hook != NULL &&
        (net.phase == NETCORE_LOBBY || net.phase == NETCORE_ROOM)) {
        online_poll_hook();
    }
    if (net.phase != NETCORE_ROOM) {
        return;
    }
    announce();
    if (playing()) {
        if (control == NULL) {
            control = task_create(0, CONTROL_LEVEL, control_step, "online");
            if (control != NULL) {
                control->destructor = control_destroy;
            }
        }
        if (++frames % SEND_FRAMES == 0) {
            send_state();
        }
    }
}
