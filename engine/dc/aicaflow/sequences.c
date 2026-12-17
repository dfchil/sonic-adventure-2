/* the game's sequences as AICAflow flows: see sequences.h */
#include <engine/dc/aicaflow/sequences.h>
#include <engine/dc/aicaflow/sfx.h>

#include <aicaflow/bank.h>
#include <aicaflow/codec.h>
#include <aicaflow/format.h>
#include <aicaflow/host.h>
#include <aicaflow/protocol.h>
#include <aicaflow/song.h>
#include <platform_shim.h>

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* the flows held at once: those of each file whose sequence banks sound
 * memory holds, such as a character's, a stage's and an event's, which on
 * the game's disc come to fewer than 70 */
#define FLOWS 128
/* a flow file's head and each flow's record */
#define FILE_MAGIC 0x31465153 /* "SQF1" */
#define FILE_HEAD 8
#define FILE_COUNT 4
#define RECORD 12
#define RECORD_BANK 0
#define RECORD_NUMBER 1
#define RECORD_ZERO 2
#define RECORD_OFFSET 4
#define RECORD_BYTES 8
#define FLOW_ALIGN 32
/* how long a start may wait for AICAflow's channels or queue */
#define START_WAIT_MS 1000
/* a lane value no lane has, so that the next frame sends the lane again */
#define LANE_UNSENT 1000
/* the total level's steps, 0.375 dB each: FALL_HALVES of them halve the
 * gain, and FALL_MOST silences it */
#define FALL_HALVES 16
#define FALL_MOST 255
#define MASTER_STEP 8
#define MASTER_MOST 15
#define GAIN_FULL 255
/* a voice's linear level at its loudest (afx_sfx_driver_total) */
#define LINEAR_FULL 255
/* manatee.drv adds a port's pan to a voice's MIDI pan of 0 to 127, whose
 * middle is PAN_MIDDLE, and turns the sum into the chip's pan
 * (afx_sfx_pan_steps) */
#define PAN_MIDDLE 64
/* manatee.drv adds a port's pitch to a voice's in 1/256 of a semitone. a
 * lane's pitch takes the frequency times 1 + value / 256, from LANE_LEAST
 * to LANE_MOST */
#define PITCH_OCTAVE 3072.0F
#define LANE_UNIT 256.0F
#define LANE_LEAST (-128)
#define LANE_MOST 127
/* a split's full send, in the quarters of manatee.drv's levels
 * (afx_sfx_driver_level), and the chip's level for it */
#define SEND_QUARTERS_FULL 60
#define SEND_FULL 15

struct flow {
    afx_asset_t asset; /* or AFX_ASSET_INVALID for a free record */
    afx_asset_t banks[AFX_MAX_FLOW_BANKS]; /* the banks it plays from */
    uint32_t bank_count;
    uint32_t channels;
    int bank; /* its sequence bank */
    int number; /* and its sequence there */
};

struct port {
    /* the flow the port plays or waits to start, or AFX_ASSET_INVALID */
    afx_asset_t flow;
    afx_instance_t instance; /* its instance, or 0 while it waits */
    uint32_t channels;
    uint32_t wanted; /* when it began to wait, in milliseconds */
    int volume;
    int paused; /* sdMidiPause's, until sdMidiContinue or a play */
    /* whether AICAflow has been asked to pause the instance, which then
     * waits for a rebuild, and AICAflow's timer tick at that */
    int held;
    uint32_t held_tick;
    int gain; /* the gain last sent, or -1 */
    /* the lane's pan and pitch that the port's pan and pitch give, the
     * port's effect level, and the lane's pan, pitch and send the instance
     * has: an instance starts at 0, and at a full send */
    int pan;
    int pitch;
    int effect;
    int pan_sent;
    int pitch_sent;
    int send_sent;
};

/* GAIN_FULL times 2 to the power -i/16, for i from 0 to 15 */
static const uint8_t gain_steps[FALL_HALVES] = {255, 244, 234, 224, 214, 205,
                                                197, 188, 180, 173, 165, 158,
                                                152, 145, 139, 133};

static struct flow flows[FLOWS];
static struct port ports[SFX_PORTS];
static int master_fall;

static uint32_t now_ms(void)
{
    return (uint32_t)afx_host_timer_ms_gettime64();
}

static int passed(uint32_t now, uint32_t when)
{
    return (int32_t)(now - when) >= 0;
}

/* AICAflow's linear gain for a fall of fall steps of the total level */
static int gain_of(int fall)
{
    if (fall <= 0) {
        return GAIN_FULL;
    }
    if (fall >= FALL_MOST) {
        return 0;
    }
    return gain_steps[fall % FALL_HALVES] >> (fall / FALL_HALVES);
}

/* the fall of the total level that the port's volume, below 0, gives a voice
 * at the full linear level: manatee.drv adds twice the volume to a voice's
 * linear level (afx_sfx_driver_total). a quieter voice falls further, which
 * the flow's one gain can't follow, and a volume above 0 raises only those */
static int volume_fall(int volume)
{
    return volume < 0 ? afx_sfx_driver_total(LINEAR_FULL + 2 * volume) : 0;
}

/* send the port's gain where it changed */
static void port_gain(struct port *port)
{
    int gain = gain_of(master_fall + volume_fall(port->volume));

    if (port->instance != 0 && !port->held && gain != port->gain &&
        afx_instance_gain(port->instance, (uint8_t)gain) == 0) {
        port->gain = gain;
    }
}

/* the lane's pan for the port's pan, as manatee.drv moves a voice at the
 * middle: the chip's steps toward the side, right above 0 */
static int lane_pan(int pan)
{
    return afx_sfx_pan_steps(PAN_MIDDLE + pan);
}

/* the lane's pitch for the port's pitch, within the lane's reach */
static int lane_pitch(int pitch)
{
    float value = LANE_UNIT * (powf(2.0F, (float)pitch / PITCH_OCTAVE) - 1.0F);

    if (value <= (float)LANE_LEAST) {
        return LANE_LEAST;
    }
    if (value >= (float)LANE_MOST) {
        return LANE_MOST;
    }
    return value < 0.0F ? -(int)(0.5F - value) : (int)(value + 0.5F);
}

/* the lane's send for the port's effect level: what the level leaves of a
 * full send as a note starts, as manatee.drv sets it. the flow's sends are
 * those of a port at 0, and the lane can only lower them, so a level above 0
 * keeps them */
static int lane_send(int level)
{
    return GAIN_FULL *
           afx_sfx_driver_level(SEND_QUARTERS_FULL, level < 0 ? level : 0) /
           SEND_FULL;
}

/* send one of the port's lane values where it changed, but to an instance
 * that AICAflow holds paused. a flow of no lanes refuses it for good, and
 * keeps the middle and its own pitch */
static void port_lane(const struct port *port, uint32_t modifier, int value,
                      int *sent)
{
    uint8_t values[32] = {0};
    int result;

    if (port->instance == 0 || port->held || value == *sent) {
        return;
    }
    values[0] = (uint8_t)value;
    result = afx_instance_lanes_set(port->instance, modifier, 0, 1, values);
    if (result == 0 || result == -AFX_BAD_COMMAND) {
        *sent = value;
    }
}

static void port_lanes(struct port *port)
{
    port_lane(port, AFX_LANE_PAN, port->pan, &port->pan_sent);
    port_lane(port, AFX_LANE_PITCH, port->pitch, &port->pitch_sent);
    port_lane(port, AFX_LANE_DSP_SEND, lane_send(port->effect),
              &port->send_sent);
}

/* whether AICAflow refused a start only for now */
static int refused_for_now(int result)
{
    return result == -AFX_NO_CHANNELS || result == -AFX_NO_FLOW_SLOTS ||
           result == -AFX_IPC_FULL || result == -AFX_BUSY;
}

/* start the port's waiting flow, which keeps waiting up to START_WAIT_MS
 * while AICAflow's channels or queue are full */
static void port_start(struct port *port)
{
    afx_instance_t instance = 0;
    int result;

    if (passed(now_ms(), port->wanted + START_WAIT_MS)) {
        afx_sfx_counts.dropped++;
        port->flow = AFX_ASSET_INVALID;
        return;
    }
    if (!afx_sfx_room(port->channels)) {
        return;
    }
    result = afx_instance_activate(port->flow, &instance);

    if (result == 0) {
        port->instance = instance;
        port->gain = -1;
        port->pan_sent = 0;
        port->pitch_sent = 0;
        port->send_sent = GAIN_FULL;
        port_gain(port);
        port_lanes(port);
        if (port->gain < 0 || port->pan_sent != port->pan ||
            port->pitch_sent != port->pitch ||
            port->send_sent != lane_send(port->effect)) {
            (void)afx_instance_stop(instance);
            port->instance = 0;
        }
    } else if (!refused_for_now(result)) {
        afx_sfx_counts.dropped++;
        port->flow = AFX_ASSET_INVALID;
    }
}

/* have AICAflow pause the port's instance, as manatee.drv pauses a port: the
 * instance's notes go, and its events wait */
static void port_hold(struct port *port)
{
    if (port->instance != 0 && !port->held &&
        afx_instance_pause(port->instance) == 0) {
        port->held = 1;
        port->held_tick = afx_status_timer_ticks();
    }
}

/* resume the port's paused instance where it stopped, as manatee.drv
 * continues a port: from the place its status names, with its next event as
 * long after the resume as it was to come after the pause, and with none of
 * the notes the pause stopped. until AICAflow reports the pause, which may
 * come after the instance's first report, the next frame tries again; an
 * instance that ends first is port_ended's. after the resume, the next frame
 * sends the port's gain and lanes again */
static void port_resume(struct port *port)
{
    afx_instance_status_t status;
    int32_t left;
    int result;

    if (passed(now_ms(), port->wanted + START_WAIT_MS)) {
        afx_sequences_stop((int)(port - ports));
        return;
    }

    if (afx_instance_status(port->instance, &status) != 0 ||
        status.state != AFX_PAUSED) {
        return;
    }
    left = (int32_t)(status.next_deadline - port->held_tick);
    if (left < 0) {
        left = 0;
    }
    result =
        afx_instance_rebuild(port->instance, NULL, 0, status.position, 0,
                             afx_status_timer_ticks() + (uint32_t)left, true);
    if (result == 0) {
        port->held = 0;
        port->gain = -1;
        port->pan_sent = LANE_UNSENT;
        port->pitch_sent = LANE_UNSENT;
        port->send_sent = LANE_UNSENT;
    } else if (!refused_for_now(result) && result != -AFX_BAD_COMMAND) {
        /* BAD_COMMAND also covers an unacknowledged pause in this driver. */
        afx_sequences_stop((int)(port - ports));
    }
}

/* whether the port's instance is gone: ended, stopped or recycled */
static int port_ended(const struct port *port)
{
    afx_instance_status_t status;

    return afx_instance_status(port->instance, &status) != 0 ||
           status.state == AFX_DONE || status.state == AFX_ERROR;
}

void afx_sequences_stop(int number)
{
    struct port *port;

    if (number < 0 || number >= SFX_PORTS) {
        return;
    }
    port = &ports[number];
    if (port->instance != 0) {
        (void)afx_instance_stop(port->instance);
        port->instance = 0;
    }
    port->held = 0;
    port->flow = AFX_ASSET_INVALID;
}

/* stop the ports that play the flow, and give it up: AICAflow frees it once
 * its instances are gone */
static void flow_free(struct flow *flow)
{
    int i;

    for (i = 0; i < SFX_PORTS; i++) {
        if (ports[i].flow == flow->asset) {
            afx_sequences_stop(i);
        }
    }
    (void)afx_asset_release(flow->asset);
    flow->asset = AFX_ASSET_INVALID;
}

static struct flow *flow_find(int bank, int number)
{
    int i;

    for (i = 0; i < FLOWS; i++) {
        if (flows[i].asset != AFX_ASSET_INVALID && flows[i].bank == bank &&
            flows[i].number == number) {
            return &flows[i];
        }
    }
    return NULL;
}

/* upload the AFX file, or AFM song, of size bytes at data as sequence number
 * of sequence bank bank, from the banks it names. it returns 0, or -1 where
 * it isn't a flow, a bank is missing or AICAflow refuses it */
static int flow_attach(int bank, int number, const uint8_t *data, uint32_t size)
{
    const afx_bank_t *banks[AFX_MAX_FLOW_BANKS];
    afx_file_header_t header;
    afx_song_header_t song;
    struct flow *flow;
    uint32_t count;
    uint32_t slot;
    int is_song = size >= 4 && afx_read32(data) == AFX_SONG_MAGIC;
    int result;
    int i;

    if (is_song) {
        if (afx_song_validate_layout(data, size, &song, NULL) != AFX_OK) {
            return -1;
        }
        /* a song names its banks as a flow does */
        memset(&header, 0, sizeof(header));
        header.flags = song.flags;
        header.banks_offset = song.banks_offset;
        header.bank_id_low = song.bank_id_low;
        header.bank_id_high = song.bank_id_high;
    } else if (afx_file_validate(data, size, &header) != AFX_OK) {
        return -1;
    }
    count = afx_file_bank_count(data, &header);
    if (count == 0 || count > AFX_MAX_FLOW_BANKS) {
        return -1;
    }
    flow = flow_find(bank, number);
    if (flow != NULL) {
        flow_free(flow);
    }
    for (i = 0; i < FLOWS && flows[i].asset != AFX_ASSET_INVALID; i++) {
    }
    if (i == FLOWS) {
        return -1;
    }
    flow = &flows[i];
    for (slot = 0; slot < count; slot++) {
        uint32_t low;
        uint32_t high;

        afx_file_bank_identity(data, &header, slot, &low, &high);
        banks[slot] = afx_sfx_programs_bank(low, high);
        if (banks[slot] == NULL) {
            return -1;
        }
        flow->banks[slot] = banks[slot]->asset;
    }
    if (is_song) {
        result = afx_song_load(banks, count, data, size, &flow->asset);
    } else {
        result = afx_flow_upload(banks, count, data, size, &flow->asset);
    }
    if (result != 0) {
        flow->asset = AFX_ASSET_INVALID;
        return -1;
    }
    flow->channels = is_song ? (song.voices ? song.voices : song.channels)
                             : header.required_channels;
    flow->bank_count = count;
    flow->bank = bank;
    flow->number = number;
    return 0;
}

int afx_sequences_attach(const void *data, uint32_t size)
{
    const uint8_t *file = data;
    uint32_t count;
    uint32_t i;
    int attached = 0;
    uint32_t free_slots = 0;

    if (file == NULL || size < FILE_HEAD || afx_read32(file) != FILE_MAGIC) {
        return -1;
    }
    count = afx_read32(file + FILE_COUNT);
    if (count > FLOWS || count > (size - FILE_HEAD) / RECORD) {
        return -1;
    }
    for (i = 0; i < FLOWS; i++) {
        free_slots += flows[i].asset == AFX_ASSET_INVALID;
    }
    for (i = 0; i < count; i++) {
        const uint8_t *record = file + FILE_HEAD + i * RECORD;
        uint32_t offset = afx_read32(record + RECORD_OFFSET);

        if (flow_find(record[RECORD_BANK], record[RECORD_NUMBER]) == NULL) {
            if (free_slots == 0) {
                return -1;
            }
            free_slots--;
        }
        if (offset < FILE_HEAD + count * RECORD ||
            afx_read16(record + RECORD_ZERO) != 0 || offset % FLOW_ALIGN != 0 ||
            !afx_range(offset, afx_read32(record + RECORD_BYTES), size)) {
            return -1;
        }
    }
    for (i = 0; i < count; i++) {
        const uint8_t *record = file + FILE_HEAD + i * RECORD;

        if (flow_attach(record[RECORD_BANK], record[RECORD_NUMBER],
                        file + afx_read32(record + RECORD_OFFSET),
                        afx_read32(record + RECORD_BYTES)) == 0) {
            attached++;
        }
    }
    return attached;
}

void afx_sequences_bank_detach(int number)
{
    int i;

    for (i = 0; i < FLOWS; i++) {
        if (flows[i].asset != AFX_ASSET_INVALID && flows[i].bank == number) {
            flow_free(&flows[i]);
        }
    }
}

void afx_sequences_programs_detach(const afx_bank_t *bank)
{
    uint32_t slot;
    int i;

    for (i = 0; i < FLOWS; i++) {
        struct flow *flow = &flows[i];

        for (slot = 0;
             flow->asset != AFX_ASSET_INVALID && slot < flow->bank_count;
             slot++) {
            if (flow->banks[slot] == bank->asset) {
                flow_free(flow);
            }
        }
    }
}

int afx_sequences_play(int number, int bank, int sequence)
{
    const struct flow *flow = flow_find(bank, sequence);
    struct port *port;

    if (number < 0 || number >= SFX_PORTS) {
        return 0;
    }
    afx_sequences_stop(number);
    port = &ports[number];
    port->paused = 0;
    if (flow == NULL) {
        return 0;
    }
    port->channels = flow->channels;
    port->flow = flow->asset;
    port->wanted = now_ms();
    port_start(port);
    return 1;
}

uint32_t afx_sequences_channels(void)
{
    uint32_t used = 0;
    int i;
    for (i = 0; i < SFX_PORTS; i++) {
        if (ports[i].instance) {
            used += ports[i].channels;
        }
    }
    return used;
}

int afx_sequences_playing(int number)
{
    if (number < 0 || number >= SFX_PORTS) {
        return 0;
    }
    return ports[number].flow != AFX_ASSET_INVALID;
}

int afx_sequences_paused(int number)
{
    return number >= 0 && number < SFX_PORTS && ports[number].paused;
}

void afx_sequences_pause(int number, int paused)
{
    struct port *port;

    if (number < 0 || number >= SFX_PORTS) {
        return;
    }
    port = &ports[number];
    if (port->paused && !paused) {
        port->wanted = now_ms();
    }
    port->paused = paused != 0;
    if (port->paused) {
        port_hold(port);
    } else if (port->held) {
        port_resume(port);
    }
}

void afx_sequences_volume(int number, int volume)
{
    if (number >= 0 && number < SFX_PORTS) {
        ports[number].volume = volume;
        port_gain(&ports[number]);
    }
}

void afx_sequences_pan(int number, int pan)
{
    if (number >= 0 && number < SFX_PORTS) {
        ports[number].pan = lane_pan(pan);
        port_lanes(&ports[number]);
    }
}

void afx_sequences_pitch(int number, int pitch)
{
    if (number >= 0 && number < SFX_PORTS) {
        ports[number].pitch = lane_pitch(pitch);
        port_lanes(&ports[number]);
    }
}

void afx_sequences_effect(int number, int level)
{
    if (number >= 0 && number < SFX_PORTS) {
        ports[number].effect = level;
        port_lanes(&ports[number]);
    }
}

void afx_sequences_master(int level)
{
    int i;

    master_fall = level <= 0 ? FALL_MOST : MASTER_STEP * (MASTER_MOST - level);
    for (i = 0; i < SFX_PORTS; i++) {
        port_gain(&ports[i]);
    }
}

void afx_sequences_frame(void)
{
    int i;

    for (i = 0; i < SFX_PORTS; i++) {
        struct port *port = &ports[i];

        if (port->flow == AFX_ASSET_INVALID) {
            continue;
        }
        if (port->instance == 0) {
            if (!port->paused) {
                port_start(port);
            }
        } else if (port_ended(port)) {
            port->instance = 0;
            port->held = 0;
            port->flow = AFX_ASSET_INVALID;
        } else if (port->paused) {
            port_hold(port);
        } else if (port->held) {
            port_resume(port);
        } else {
            port_gain(port);
            port_lanes(port);
        }
    }
}

void afx_sequences_shutdown(void)
{
    int i;

    for (i = 0; i < FLOWS; i++) {
        if (flows[i].asset != AFX_ASSET_INVALID) {
            flow_free(&flows[i]);
        }
    }
}
