/* the sound library's MIDI over AICAflow, as sfx.h says.
 *
 * a program bank's header holds the offset of its programs' table at 0x10
 * and their count at 0x14, and the offset of its curves at 0x18 and their
 * count at 0x1c. a curve maps 0 to 127 to a level of 0 to 127. a program
 * holds the offsets of its four layers, 0 for none. a layer holds its count
 * of splits, the offset of the first, and how far a full bend moves its
 * notes, up and down, in semitones. a split is 48 bytes: the registers, its
 * key and velocity ranges, its own note, its fine tune in cents and its
 * curve. offsets count from the bank's start. a sequence bank holds its
 * count of sequences at 12 and the offset of each from 16. a sequence holds
 * its events from 12.
 *
 * the levels and the sequences' events are as the PC backend of the first
 * game's port reads its own driver's (sonic-adventure's engine/pc/sound.cpp),
 * and the pan as this game's driver, manatee.drv 2.02.08, gives it: a
 * split's own pan, moved by the channel's, through the driver's table, which
 * keeps a MIDI pan of 48 to 79 in the middle and moves the far side a 3 dB
 * step lower each 8, 8, 8, 4, 4, 4, 2, 2, 2, 1, 1, 1, 1, 1 and 1 pans out,
 * and the same toward 0. the splits are as manatools reads them
 * (github.com/dakrk/manatools, src/manatools/mpb.cpp) */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/sequences.h>
#include <engine/dc/aicaflow/sfx.h>

#include <aicaflow/bank.h>
#include <aicaflow/codec.h>
#include <aicaflow/host.h>
#include <platform_shim.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* the banks attached at once, of each kind */
#define BANKS 16
/* the voices kept at once. AICAflow's channels and instances bound the
 * voices that sound */
#define VOICES 64
/* the most splits a program bank may hold, all programs together */
#define SPLITS_MOST 4096
#define LAYERS 4
#define CURVE 128

/* a program bank's header, a layer's head and a split */
#define BANK_HEADER 0x30
#define BANK_PROGRAMS 0x10
#define BANK_PROGRAM_COUNT 0x14
#define BANK_CURVES 0x18
#define BANK_CURVE_COUNT 0x1c
#define PROGRAMS_MOST 128
#define CURVES_MOST 128
#define LAYER_HEAD 0x10
#define LAYER_SPLITS 0x04
#define LAYER_BEND_UP 0x0c
#define LAYER_BEND_DOWN 0x0d
#define SPLIT 0x30
#define SPLITS_IN_LAYER_MOST 128
#define SPLIT_KEY_LOW 0x24
#define SPLIT_KEY_HIGH 0x25
#define SPLIT_BASE 0x26
#define SPLIT_FINE 0x27
#define SPLIT_CURVE 0x2a
#define SPLIT_VELOCITY_LOW 0x2b
#define SPLIT_VELOCITY_HIGH 0x2c
/* a bend range of 0 bends 2 semitones */
#define BEND_DEFAULT 2

/* the bits of a channel's CONTROL word: the sample address's high bits, its
 * format, its loop, a source of noise in place of a sample, and the key */
#define CONTROL_ADDRESS 0x007f
#define CONTROL_FORMAT_SHIFT 7
#define CONTROL_FORMAT 3
#define CONTROL_LOOP 0x0200
#define CONTROL_NOISE 0x0400
#define CONTROL_KEY 0xc000
#define FORMAT_PCM16 0
#define FORMAT_PCM8 1

/* ENV_DR: the release rate, and the key rate scaling. a KRS of 15 scales
 * nothing */
#define ENV_RATE 0x1f
#define ENV_KRS_SHIFT 10
#define ENV_KRS 15
#define KRS_NONE 15
/* PITCH: the octave, -8 to 7, over the fraction of an octave in 1024ths */
#define PITCH_OCTAVE_SHIFT 11
#define PITCH_OCTAVE 15
#define PITCH_FNS 0x3ff
/* DSP_SEND: the send's level over the DSP input it goes to. DIRECT: the
 * direct level over the pan; manatee.drv reads the level and the two bits
 * below it as four times the level (LEVEL_QUARTERS). MIX: the total level,
 * the attenuation in 0.375 dB steps, over the filter's bits */
#define SEND_LEVEL_SHIFT 4
#define SEND_LEVEL 0xf0
#define SEND_INPUT 0x0f
#define DIRECT_LEVEL 0xff00
#define DIRECT_LEVEL_SHIFT 8
#define DIRECT_QUARTERS_SHIFT 6
#define DIRECT_PAN (PAN_LEFT | PAN_STEP_MASK)
#define LEVEL_QUARTERS 63
#define MIX_TOTAL_SHIFT 8
#define MIX_LOW 0x00ff
/* the total level's quietest, and 3 dB in its steps: one step of the master
 * volume, which runs to MASTER_MOST */
#define TOTAL_MOST 255
#define MASTER_STEP 8
#define MASTER_MOST 15
/* the linear level manatee.drv works a voice's total level out in, the
 * shift that brings its product of velocity, loudness and total level to it,
 * and the one that brings a volume times an expression to a loudness of 0 to
 * 127 */
#define LINEAR_MOST 255
#define LINEAR_SHIFT 14
#define LOUDNESS_SHIFT 7

/* a sequence bank's header and a sequence's, and the events a sequence's
 * controls are read from: a note, whose first byte holds its channel and
 * whose bits NOTE_LONG_GATE and NOTE_LONG_STEP make its gate and its step two
 * bytes, a controller, a program, a tempo, one whose third byte goes unread,
 * and the end */
#define SEQUENCE_BANK_HEADER 16
#define SEQUENCE_COUNT 12
#define SEQUENCE_HEADER 12
#define SEQUENCE_EVENTS_MOST 4096
#define NOTE_LONG_GATE 0x20
#define NOTE_LONG_STEP 0x10
#define EVENT_SKIP 0x82
#define EVENT_TEMPO 0x84

#define MIDI_NOTE_OFF 0x80
#define MIDI_NOTE_ON 0x90
#define MIDI_CONTROL 0xb0
#define MIDI_PROGRAM 0xc0
#define MIDI_BEND 0xe0
#define MIDI_KIND 0xf0
#define MIDI_CHANNEL 0x0f
#define MIDI_DATA 0x7f
#define MIDI_MAX 127
#define CONTROL_BANK 0
#define CONTROL_BANK_LOW 32
#define CONTROL_VOLUME 7
#define CONTROL_PAN 10
#define CONTROL_EXPRESSION 11
#define CONTROL_SOUND_OFF 120
#define CONTROL_RESET 121
#define CONTROL_NOTES_OFF 123
#define BEND_MIDDLE 0x2000
#define BEND_BITS 7
/* a MIDI pan's middle, and the chip's pan: a count of 3 dB steps by which
 * the side away from the pan falls, with PAN_LEFT for a pan to the left,
 * which lowers the right */
#define PAN_MIDDLE 64
#define PAN_HELD 16
#define PAN_STEPS 15
#define PAN_STEP_MASK 0x0f
#define PAN_LEFT 0x10

/* the chip's rate, and Q16's one */
#define RATE 44100
#define ONE 65536
#define CENTS_OCTAVE 1200
#define CENTS_SEMITONE 100
#define CENTS_STEP 25
/* a voice of a sample that doesn't loop stops this long after its end */
#define ONE_SHOT_SLACK_MS 50
/* the longest wait for a release to end */
#define RELEASE_MOST_MS 8000
/* how long a voice may wait for AICAflow to take its start */
#define START_WAIT_MS 100
/* how long a detach waits for AICAflow to give its voices' channels back */
#define DETACH_WAIT_MS 100
/* a bank's identity: AICAforge's FNV-1a of its bytes, from two seeds */
#define IDENTITY_SEED 2166136261U
#define IDENTITY_SEED_HIGH (IDENTITY_SEED ^ 0x9e3779b9U)
#define IDENTITY_PRIME 16777619U

/* a voice's state, and the patches it waits to send */
enum { VOICE_FREE, VOICE_START, VOICE_ON, VOICE_RELEASE };
#define SEND_RELEASE 0x01
#define SEND_PITCH 0x02
#define SEND_DIRECT 0x04
#define SEND_MIX 0x08
#define SEND_DSP 0x10
#define SEND_ALL (SEND_PITCH | SEND_DIRECT | SEND_MIX | SEND_DSP)

/* what a frame's call of AICAflow came to: go on, or wait for the next
 * frame, where AICAflow's queue is full */
enum { GO_ON, BLOCKED };

#define SPLIT_LOOPS 0x01
#define SPLIT_OWNS_FLOW 0x02

/* a split, as a note needs it, and the flow that plays it */
struct split {
    afx_asset_t flow; /* or AFX_ASSET_INVALID where it can't play */
    uint16_t env_dr;
    uint16_t pitch;
    uint16_t direct;
    uint16_t mix;
    uint16_t loop_end; /* the samples the split plays, without a loop */
    uint8_t dsp_send; /* its registers' */
    uint8_t key_low;
    uint8_t key_high;
    uint8_t velocity_low;
    uint8_t velocity_high; /* 0 takes any velocity */
    uint8_t base;
    uint8_t curve;
    int8_t fine;
    uint8_t flags; /* the SPLIT_ bits */
};

/* a layer: count splits from first in its bank's table */
struct layer {
    uint16_t first;
    uint8_t count;
    uint8_t bend_up;
    uint8_t bend_down;
};

struct programs {
    int number; /* the bank's number, or -1 for none */
    afx_bank_t bank;
    uint32_t program_count;
    struct layer *layers; /* LAYERS for each program */
    struct split *splits;
    uint32_t split_count;
    uint8_t *curves; /* CURVE for each */
    uint32_t curve_count;
};

struct sequences {
    int number; /* the bank's number, or -1 for none */
    uint8_t *data;
    uint32_t size;
};

struct channel {
    uint8_t bank;
    uint8_t program;
    uint8_t volume;
    uint8_t expression;
    uint8_t pan;
    uint16_t bend;
};

struct voice {
    afx_instance_t instance;
    uint32_t born; /* when the note came, in milliseconds */
    uint32_t end; /* when to stop it, or 0 for never */
    struct programs *programs;
    uint16_t split;
    uint8_t state;
    uint8_t send; /* the SEND_ bits */
    uint8_t port;
    uint8_t channel;
    uint8_t key;
    uint8_t velocity;
    uint8_t priority;
    uint8_t bend_up;
    uint8_t bend_down;
    uint8_t dsp_send; /* the DSP_SEND word, as the note found its port */
};

/* 2 to the power i/48, in 65536ths, for i from 0 to 48 */
static const uint32_t octave_steps[49] = {
    65536,  66489,  67456,  68438,  69433,  70443,  71468,  72507,  73562,
    74632,  75717,  76819,  77936,  79069,  80220,  81386,  82570,  83771,
    84990,  86226,  87480,  88752,  90043,  91353,  92682,  94030,  95398,
    96785,  98193,  99621,  101070, 102540, 104032, 105545, 107080, 108638,
    110218, 111821, 113448, 115098, 116772, 118470, 120194, 121942, 123715,
    125515, 127341, 129193, 131072};
/* the chip's total level that manatee.drv sets for a voice's linear level
 * of 0 to 255 (voice_mix): its table at 0x4f70, about 47 steps for each
 * halving */
static const uint8_t driver_totals[LINEAR_MOST + 1] = {
    255, 251, 247, 243, 239, 235, 231, 227, 223, 219, 215, 209, 203, 197, 193,
    187, 183, 179, 177, 173, 169, 165, 163, 159, 157, 153, 151, 149, 147, 145,
    143, 141, 139, 137, 135, 133, 131, 129, 127, 125, 123, 122, 121, 119, 117,
    116, 115, 113, 111, 110, 109, 108, 107, 105, 103, 102, 101, 100, 99,  98,
    97,  96,  95,  94,  93,  92,  91,  90,  89,  88,  87,  86,  85,  84,  83,
    82,  81,  80,  79,  78,  77,  77,  76,  76,  75,  74,  73,  72,  71,  71,
    70,  70,  69,  68,  67,  66,  65,  65,  64,  64,  63,  62,  61,  61,  60,
    60,  59,  59,  58,  58,  57,  56,  55,  55,  54,  54,  53,  53,  52,  52,
    51,  51,  50,  50,  49,  49,  48,  48,  47,  47,  46,  46,  45,  45,  44,
    44,  43,  43,  42,  42,  41,  41,  40,  40,  39,  39,  38,  38,  37,  37,
    36,  36,  35,  35,  35,  34,  34,  34,  33,  33,  32,  32,  31,  31,  30,
    30,  29,  29,  29,  28,  28,  28,  27,  27,  27,  26,  26,  26,  25,  25,
    24,  24,  23,  23,  23,  22,  22,  22,  21,  21,  21,  20,  20,  20,  19,
    19,  19,  18,  18,  18,  17,  17,  17,  16,  16,  16,  15,  15,  15,  14,
    14,  14,  13,  13,  13,  13,  12,  12,  12,  12,  11,  11,  11,  10,  10,
    10,  9,   9,   9,   8,   8,   8,   7,   7,   7,   7,   6,   6,   6,   6,
    5,   5,   5,   5,   4,   4,   4,   4,   3,   3,   2,   2,   1,   1,   0,
    0,
};
/* the runs of MIDI pans that pan_steps turns into each of the chip's steps
 * away from the middle */
static const uint8_t pan_runs[PAN_STEPS] = {8, 8, 8, 4, 4, 4, 2, 2,
                                            2, 1, 1, 1, 1, 1, 1};
/* the share of an octave that each quarter of the four rates in which a
 * decay's time halves leaves of it, in thousandths */
static const uint16_t rate_quarters[4] = {1000, 841, 707, 595};
/* the chip's level, 0 to 15, that manatee.drv sets as a note starts for a
 * send's or a direct level of 0 to 63 in quarters (afx_sfx_driver_level): its
 * table at 0x5070. at a port's level of 0, a split's level of 1 to 14 plays 3
 * to 9 dB louder than its registers hold */
static const uint8_t driver_levels[LEVEL_QUARTERS + 1] = {
    0,  1,  1,  2,  2,  3,  3,  3,  4,  4,  4,  5,  5,  5,  6,  6,
    6,  7,  7,  7,  8,  8,  8,  8,  9,  9,  9,  9,  10, 10, 10, 10,
    10, 11, 11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13,
    13, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15};

struct afx_sfx_counts afx_sfx_counts;

static struct programs program_banks[BANKS];
static struct sequences sequence_banks[BANKS];
static struct channel channels[SFX_PORTS][SFX_CHANNELS];
static struct voice voices[VOICES];
static int set_up;
static int mono;
/* the master volume's fall, in the total level's steps */
static int master_fall;
/* each port's effect level, -128 to 127, as sdMidiSetFxLev gives it */
static int8_t port_effects[SFX_PORTS];

static uint32_t now_ms(void)
{
    uint32_t now = (uint32_t)afx_host_timer_ms_gettime64();

    /* 0 is a voice's end that never comes */
    return now != 0 ? now : 1;
}

/* whether the time when has come by now */
static int passed(uint32_t now, uint32_t when)
{
    return (int32_t)(now - when) >= 0;
}

static void channels_reset(void)
{
    int port;
    int i;

    for (port = 0; port < SFX_PORTS; port++) {
        for (i = 0; i < SFX_CHANNELS; i++) {
            struct channel *channel = &channels[port][i];

            channel->bank = 0;
            channel->program = 0;
            channel->volume = 100;
            channel->expression = MIDI_MAX;
            channel->pan = 64;
            channel->bend = BEND_MIDDLE;
        }
    }
}

static void set_up_once(void)
{
    int i;

    if (set_up) {
        return;
    }
    set_up = 1;
    for (i = 0; i < BANKS; i++) {
        program_banks[i].number = -1;
        sequence_banks[i].number = -1;
    }
    channels_reset();
}

/* the cents of a PITCH word above the chip's rate */
static int32_t pitch_cents(uint16_t word)
{
    int32_t octave = (word >> PITCH_OCTAVE_SHIFT) & PITCH_OCTAVE;
    uint32_t ratio = ONE + ((uint32_t)(word & PITCH_FNS) << 6);
    int32_t i = 0;

    if (octave > 7) {
        octave -= 16;
    }
    while (i < 47 && octave_steps[i + 1] <= ratio) {
        i++;
    }
    return octave * CENTS_OCTAVE + i * CENTS_STEP +
           (int32_t)((ratio - octave_steps[i]) * CENTS_STEP /
                     (octave_steps[i + 1] - octave_steps[i]));
}

/* 2 to the power cents/1200: the ratio within its octave, in 65536ths, and
 * the octave */
static uint32_t cents_ratio(int32_t cents, int32_t *octave)
{
    int32_t whole = cents >= 0 ? cents / CENTS_OCTAVE
                               : -((CENTS_OCTAVE - 1 - cents) / CENTS_OCTAVE);
    int32_t rest = cents - whole * CENTS_OCTAVE;
    int32_t i = rest / CENTS_STEP;
    int32_t part = rest % CENTS_STEP;

    *octave = whole;
    return octave_steps[i] + (octave_steps[i + 1] - octave_steps[i]) *
                                 (uint32_t)part / CENTS_STEP;
}

/* the PITCH word of cents above the chip's rate, held to the chip's range */
static uint16_t pitch_word(int32_t cents)
{
    int32_t octave;
    uint32_t ratio = cents_ratio(cents, &octave);
    uint32_t fns = (ratio - ONE + 32) >> 6;

    if (octave < -8) {
        return (uint16_t)(8 << PITCH_OCTAVE_SHIFT);
    }
    if (octave > 7) {
        return (uint16_t)(7 << PITCH_OCTAVE_SHIFT | PITCH_FNS);
    }
    if (fns > PITCH_FNS) {
        fns = PITCH_FNS;
    }
    return (uint16_t)(((uint32_t)octave & PITCH_OCTAVE) << PITCH_OCTAVE_SHIFT |
                      fns);
}

static const struct split *voice_split(const struct voice *voice)
{
    return &voice->programs->splits[voice->split];
}

/* the voice's pitch in cents above the chip's rate: the split's own, its
 * key from the split's note, the split's fine tune and the channel's bend */
static int32_t voice_cents(const struct voice *voice)
{
    const struct split *split = voice_split(voice);
    const struct channel *channel = &channels[voice->port][voice->channel];
    int32_t bend = (int32_t)channel->bend - BEND_MIDDLE;
    int32_t range = bend >= 0 ? voice->bend_up : voice->bend_down;

    return pitch_cents(split->pitch) +
           CENTS_SEMITONE * ((int32_t)voice->key - split->base) + split->fine +
           bend * range * CENTS_SEMITONE / BEND_MIDDLE;
}

/* x within 0 to 127 */
static int32_t midi_value(int32_t x)
{
    return x < 0 ? 0 : x > MIDI_MAX ? MIDI_MAX : x;
}

/* x, 0 to 127, by the bank's curve: x itself in a bank without curves */
static int32_t curve_value(const struct programs *programs, uint32_t curve,
                           int32_t x)
{
    x = midi_value(x);
    if (programs->curve_count == 0) {
        return x;
    }
    if (curve >= programs->curve_count) {
        curve = 0;
    }
    return programs->curves[curve * CURVE + (uint32_t)x];
}

int afx_sfx_driver_total(int linear)
{
    return driver_totals[linear < 0             ? 0
                         : linear > LINEAR_MOST ? LINEAR_MOST
                                                : linear];
}

/* the MIX word, as manatee.drv sets it as a note starts and as the volume or
 * expression moves (0x1460 and 0x25f8): the velocity by the split's curve,
 * the channel's volume times its expression, and what the split's total
 * level leaves of 256, multiplied to a linear level of 0 to 255, and the
 * chip's total level for it by driver_totals. the driver keeps the product's
 * low byte, which only a curve past 127 overflows. then the master volume's
 * fall */
static uint16_t voice_mix(const struct voice *voice)
{
    const struct split *split = voice_split(voice);
    const struct channel *channel = &channels[voice->port][voice->channel];
    int32_t velocity =
        curve_value(voice->programs, split->curve, voice->velocity);
    int32_t loudness = ((midi_value(channel->volume) + 1) *
                            (midi_value(channel->expression) + 1) -
                        1) >>
                       LOUDNESS_SHIFT;
    int32_t room = TOTAL_MOST + 1 - (split->mix >> MIX_TOTAL_SHIFT);
    int32_t linear =
        (((velocity + 1) * (loudness + 1) * room - 1) >> LINEAR_SHIFT) &
        LINEAR_MOST;
    int32_t total = driver_totals[linear] + master_fall;

    if (total > TOTAL_MOST) {
        total = TOTAL_MOST;
    }
    return (uint16_t)((uint32_t)total << MIX_TOTAL_SHIFT |
                      (split->mix & MIX_LOW));
}

/* the MIDI pan, 0 to 127, that manatee.drv reads a split's own pan, the
 * chip's, as: the middle of the run of pans that pan_steps gives it for */
static int split_pan(uint16_t direct)
{
    int steps = direct & PAN_STEP_MASK;
    int pan = PAN_MIDDLE + PAN_HELD;
    int i;

    if (steps == 0) {
        return PAN_MIDDLE;
    }
    for (i = 0; i < steps - 1; i++) {
        pan += pan_runs[i];
    }
    pan += pan_runs[steps - 1] / 2;
    return (direct & PAN_LEFT) ? MIDI_MAX - pan : pan;
}

int afx_sfx_pan_steps(int pan)
{
    int away;
    int steps;

    if (pan > MIDI_MAX) {
        pan = MIDI_MAX;
    } else if (pan < 0) {
        pan = 0;
    }
    away = pan >= PAN_MIDDLE ? pan - (PAN_MIDDLE + PAN_HELD)
                             : PAN_MIDDLE - PAN_HELD - 1 - pan;
    for (steps = 0; steps < PAN_STEPS && away >= 0; steps++) {
        away -= pan_runs[steps];
    }
    return pan >= PAN_MIDDLE ? steps : -steps;
}

int afx_sfx_driver_level(int quarters, int port_level)
{
    int level = quarters + ((port_level + 128) >> 1) - 64;

    if (level < 0) {
        level = 0;
    } else if (level > LEVEL_QUARTERS) {
        level = LEVEL_QUARTERS;
    }
    return driver_levels[level];
}

/* the DSP_SEND word of a note of the split on the port: its send's level by
 * the port's effect level, to its own input */
static uint8_t note_dsp_send(const struct split *split, int port)
{
    int quarters = (split->dsp_send & SEND_LEVEL) >> (SEND_LEVEL_SHIFT - 2);

    return (uint8_t)(afx_sfx_driver_level(quarters, port_effects[port])
                         << SEND_LEVEL_SHIFT |
                     (split->dsp_send & SEND_INPUT));
}

/* the DIRECT word: the split's direct level, at its own pan moved by the
 * channel's, as manatee.drv adds the two */
static uint16_t voice_direct(const struct voice *voice)
{
    const struct split *split = voice_split(voice);
    const struct channel *channel = &channels[voice->port][voice->channel];
    int steps = mono ? 0
                     : afx_sfx_pan_steps(split_pan(split->direct) +
                                         channel->pan - PAN_MIDDLE);

    return (uint16_t)((split->direct & DIRECT_LEVEL) |
                      (steps < 0 ? PAN_LEFT | -steps : steps));
}

/* how long a release at the split's rate takes over the chip's whole range,
 * or at least that, at a pitch of cents. the chip doubles a rate and adds
 * the key's scaling to it. the time halves for each four of that, from
 * about 118 seconds at 2, and this adds half again. 0 is a release that
 * never ends */
static uint32_t release_ms(const struct split *split, int32_t cents)
{
    int32_t rate = split->env_dr & ENV_RATE;
    int32_t krs = (split->env_dr >> ENV_KRS_SHIFT) & ENV_KRS;
    int32_t octave;
    uint32_t ms;

    if (rate == 0) {
        return 0;
    }
    (void)cents_ratio(cents, &octave);
    rate = 2 * rate + (krs != KRS_NONE ? 2 * (octave + krs) : 0);
    if (rate < 2) {
        return RELEASE_MOST_MS;
    }
    if (rate > 63) {
        rate = 63;
    }
    ms = (118200U >> ((rate - 2) / 4)) * rate_quarters[(rate - 2) % 4] / 1000;
    ms = ms * 3 / 2 + 1;
    return ms < RELEASE_MOST_MS ? ms : RELEASE_MOST_MS;
}

/* how long the split's sample plays at a pitch of cents, with its slack.
 * the pitch holds to the chip's eight octaves either way, as pitch_word's */
static uint32_t sample_ms(const struct split *split, int32_t cents)
{
    int32_t octave;
    uint64_t rate = (uint64_t)RATE * cents_ratio(cents, &octave);

    if (octave < -8) {
        rate = (uint64_t)RATE * ONE;
        octave = -8;
    } else if (octave > 7) {
        rate = (uint64_t)RATE * 2 * ONE;
        octave = 7;
    }
    rate = octave >= 0 ? rate << octave : rate >> -octave;
    return (uint32_t)(((uint64_t)split->loop_end << 16) * 1000 / rate) +
           ONE_SHOT_SLACK_MS;
}

static void voice_free(struct voice *voice)
{
    memset(voice, 0, sizeof(*voice));
}

/* stop the voice's instance at once, and free it */
static void voice_stop(struct voice *voice)
{
    if (voice->instance != 0) {
        (void)afx_instance_stop(voice->instance);
    }
    voice_free(voice);
}

/* release the voice, as a note-off does. a voice that hasn't started never
 * sounds. a release that never ends stops it at once */
static void voice_release(struct voice *voice, uint32_t now)
{
    uint32_t ms;
    uint32_t end;

    if (voice->state == VOICE_START) {
        voice_free(voice);
        return;
    }
    if (voice->state != VOICE_ON) {
        return;
    }
    voice->state = VOICE_RELEASE;
    voice->send |= SEND_RELEASE;
    ms = release_ms(voice_split(voice), voice_cents(voice));
    end = now + ms;
    if (end == 0) {
        end = 1;
    }
    if (voice->end == 0 || (int32_t)(end - voice->end) < 0) {
        voice->end = end;
    }
}

/* whether voice gives up its channel before other: one of lower priority
 * first, then one released, then the older */
static int voice_sooner(const struct voice *voice, const struct voice *other)
{
    int released = voice->state == VOICE_RELEASE;
    int other_released = other->state == VOICE_RELEASE;

    if (voice->priority != other->priority) {
        return voice->priority < other->priority;
    }
    if (released != other_released) {
        return released;
    }
    return (int32_t)(voice->born - other->born) < 0;
}

/* the voice whose channel a note of priority may take, of those of no
 * higher priority, or null for none. where started isn't 0, it takes only a
 * voice that has started, and so holds a channel */
static struct voice *voice_victim(uint8_t priority, int started)
{
    struct voice *found = NULL;
    int i;

    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state == VOICE_FREE || voice->priority > priority ||
            (started && voice->instance == 0)) {
            continue;
        }
        if (found == NULL || voice_sooner(voice, found)) {
            found = voice;
        }
    }
    return found;
}

/* a free voice, or one taken from a voice the note of priority outranks */
static struct voice *voice_take(uint8_t priority)
{
    struct voice *victim;
    int i;

    for (i = 0; i < VOICES; i++) {
        if (voices[i].state == VOICE_FREE) {
            return &voices[i];
        }
    }
    victim = voice_victim(priority, 0);
    if (victim == NULL) {
        return NULL;
    }
    afx_sfx_counts.steals++;
    voice_stop(victim);
    return victim;
}

/* the identity AICAforge's flows give the bank of size bytes at data, as
 * they name a game's own banks (sequences.h). neither half is 0 */
static afx_bank_id_t bank_identity(const uint8_t *data, uint32_t size)
{
    afx_bank_id_t id = {IDENTITY_SEED, IDENTITY_SEED_HIGH};
    uint32_t i;

    for (i = 0; i < size; i++) {
        id.low = (id.low ^ data[i]) * IDENTITY_PRIME;
        id.high = (id.high ^ data[i]) * IDENTITY_PRIME;
    }
    id.low = id.low != 0 ? id.low : 1;
    id.high = id.high != 0 ? id.high : 1;
    return id;
}

static struct programs *programs_find(int number)
{
    int i;

    for (i = 0; i < BANKS; i++) {
        if (program_banks[i].number == number) {
            return &program_banks[i];
        }
    }
    return NULL;
}

static struct sequences *sequences_find(int number)
{
    int i;

    for (i = 0; i < BANKS; i++) {
        if (sequence_banks[i].number == number) {
            return &sequence_banks[i];
        }
    }
    return NULL;
}

/* start a voice for each layer of the channel's program whose splits take
 * the key and velocity */
static void note_on(int port, int channel_number, uint8_t key, uint8_t velocity,
                    uint8_t priority)
{
    const struct channel *channel = &channels[port][channel_number];
    struct programs *programs = programs_find(channel->bank);
    const struct layer *layers;
    uint32_t now = now_ms();
    int played = 0;
    int i;

    /* a key that sounds already on the channel is released first */
    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && voice->state != VOICE_RELEASE &&
            voice->port == port && voice->channel == channel_number &&
            voice->key == key) {
            voice_release(voice, now);
        }
    }
    if (programs == NULL || channel->program >= programs->program_count) {
        afx_sfx_counts.unplayed++;
        return;
    }
    layers = &programs->layers[channel->program * LAYERS];
    for (i = 0; i < LAYERS; i++) {
        const struct layer *layer = &layers[i];
        uint32_t s;

        for (s = layer->first; s < (uint32_t)layer->first + layer->count; s++) {
            const struct split *split = &programs->splits[s];
            struct voice *voice;

            if (key < split->key_low || key > split->key_high ||
                (split->velocity_high != 0 &&
                 (velocity < split->velocity_low ||
                  velocity > split->velocity_high))) {
                continue;
            }
            if (split->flow == AFX_ASSET_INVALID) {
                break;
            }
            voice = voice_take(priority);
            if (voice == NULL) {
                afx_sfx_counts.dropped++;
                break;
            }
            voice->state = VOICE_START;
            voice->born = now;
            voice->programs = programs;
            voice->split = (uint16_t)s;
            voice->port = (uint8_t)port;
            voice->channel = (uint8_t)channel_number;
            voice->key = key;
            voice->velocity = velocity;
            voice->priority = priority;
            voice->bend_up = layer->bend_up;
            voice->bend_down = layer->bend_down;
            voice->dsp_send = note_dsp_send(split, port);
            played = 1;
            break;
        }
    }
    if (played) {
        afx_sfx_counts.notes++;
    } else {
        afx_sfx_counts.unplayed++;
    }
}

static void note_off(int port, int channel, uint8_t key)
{
    uint32_t now = now_ms();
    int i;

    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && voice->port == port &&
            voice->channel == channel && voice->key == key) {
            voice_release(voice, now);
        }
    }
}

/* mark the patches send for each voice of the channel, or of every channel
 * where channel is -1 */
static void channel_send(int port, int channel, uint8_t send)
{
    int i;

    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && (port < 0 || voice->port == port) &&
            (channel < 0 || voice->channel == channel)) {
            voice->send |= send;
        }
    }
}

static void channel_release(int port, int channel)
{
    uint32_t now = now_ms();
    int i;

    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && voice->port == port &&
            (channel < 0 || voice->channel == channel)) {
            voice_release(voice, now);
        }
    }
}

static void controller(int port, int channel_number, uint8_t number,
                       uint8_t value)
{
    struct channel *channel = &channels[port][channel_number];

    switch (number) {
    case CONTROL_BANK:
    case CONTROL_BANK_LOW:
        channel->bank = value;
        break;
    case CONTROL_VOLUME:
        channel->volume = value;
        channel_send(port, channel_number, SEND_MIX);
        break;
    case CONTROL_PAN:
        channel->pan = value;
        channel_send(port, channel_number, SEND_DIRECT);
        break;
    case CONTROL_EXPRESSION:
        channel->expression = value;
        channel_send(port, channel_number, SEND_MIX);
        break;
    case CONTROL_SOUND_OFF:
    case CONTROL_NOTES_OFF:
        channel_release(port, channel_number);
        break;
    case CONTROL_RESET:
        channel->expression = MIDI_MAX;
        channel->bend = BEND_MIDDLE;
        channel_send(port, channel_number, SEND_MIX | SEND_PITCH);
        break;
    default:
        break;
    }
}

void afx_sfx_midi(int port, uint8_t status, uint8_t first, uint8_t second,
                  uint8_t priority)
{
    int channel = status & MIDI_CHANNEL;

    set_up_once();
    if (port < 0 || port >= SFX_PORTS) {
        return;
    }
    first &= MIDI_DATA;
    second &= MIDI_DATA;
    switch (status & MIDI_KIND) {
    case MIDI_NOTE_OFF:
        note_off(port, channel, first);
        break;
    case MIDI_NOTE_ON:
        if (second == 0) {
            note_off(port, channel, first);
        } else {
            note_on(port, channel, first, second, priority);
        }
        break;
    case MIDI_CONTROL:
        controller(port, channel, first, second);
        break;
    case MIDI_PROGRAM:
        channels[port][channel].program = first;
        break;
    case MIDI_BEND:
        channels[port][channel].bend = (uint16_t)(first | second << BEND_BITS);
        channel_send(port, channel, SEND_PITCH);
        break;
    default:
        break;
    }
}

void afx_sfx_port_stop(int port)
{
    set_up_once();
    if (port >= 0 && port < SFX_PORTS) {
        channel_release(port, -1);
    }
}

void afx_sfx_port_effect(int port, int level)
{
    if (port >= 0 && port < SFX_PORTS) {
        port_effects[port] = (int8_t)(level < -128  ? -128
                                      : level > 127 ? 127
                                                    : level);
    }
}

void afx_sfx_mono(int on)
{
    set_up_once();
    if (mono != (on != 0)) {
        mono = on != 0;
        channel_send(-1, -1, SEND_DIRECT);
    }
}

void afx_sfx_master(int level)
{
    int fall = level == 0 ? TOTAL_MOST : MASTER_STEP * (MASTER_MOST - level);

    set_up_once();
    if (fall != master_fall) {
        master_fall = fall;
        channel_send(-1, -1, SEND_MIX);
    }
}

/* what a call of AICAflow for a voice came to: the voice goes on, its
 * instance has ended, or AICAflow's queue is full */
static int voice_result(struct voice *voice, int result)
{
    if (result == -AFX_IPC_FULL || result == -AFX_BUSY) {
        return BLOCKED;
    }
    if (result != 0) {
        voice_free(voice);
    }
    return GO_ON;
}

/* send the voice's waiting release, and its patches in one */
static int voice_patch(struct voice *voice)
{
    static const uint8_t muted[32] = {1};
    uint16_t values[4];
    uint32_t mask = 0;
    int count = 0;
    int result;

    /* the flow's one lane muted keys its channel off, so that it sounds its
     * release */
    if (voice->send & SEND_RELEASE) {
        result =
            afx_instance_lanes_set(voice->instance, AFX_LANE_MUTE, 0, 1, muted);
        if (result != 0) {
            return voice_result(voice, result);
        }
        voice->send &= ~SEND_RELEASE;
    }
    /* in the fields' order, as afx_instance_patch takes them */
    if (voice->send & SEND_PITCH) {
        mask |= 1U << AFX_FIELD_PITCH;
        values[count++] = pitch_word(voice_cents(voice));
    }
    if (voice->send & SEND_DSP) {
        mask |= 1U << AFX_FIELD_DSP_SEND;
        values[count++] = voice->dsp_send;
    }
    if (voice->send & SEND_DIRECT) {
        mask |= 1U << AFX_FIELD_DIRECT;
        values[count++] = voice_direct(voice);
    }
    if (voice->send & SEND_MIX) {
        mask |= 1U << AFX_FIELD_MIX;
        values[count++] = voice_mix(voice);
    }
    if (mask == 0) {
        return GO_ON;
    }
    result = afx_instance_patch(voice->instance, 0, mask, values);
    if (result != 0) {
        return voice_result(voice, result);
    }
    /* a new pitch moves a one-shot's end no sooner */
    if ((voice->send & SEND_PITCH) && voice->state == VOICE_ON &&
        !(voice_split(voice)->flags & SPLIT_LOOPS)) {
        uint32_t end =
            now_ms() + sample_ms(voice_split(voice), voice_cents(voice));

        if ((int32_t)(end - voice->end) > 0) {
            voice->end = end != 0 ? end : 1;
        }
    }
    voice->send = 0;
    return GO_ON;
}

/* start the voice's flow, from a voice it outranks where AICAflow has no
 * channel or instance for it, and patch its pitch, level and pan in */
static int voice_start(struct voice *voice, uint32_t now)
{
    const struct split *split = voice_split(voice);
    afx_instance_t instance = 0;
    int result = afx_instance_activate(split->flow, &instance);

    if (result == -AFX_NO_CHANNELS || result == -AFX_NO_FLOW_SLOTS) {
        struct voice *victim = voice_victim(voice->priority, 1);

        if (victim != NULL) {
            result =
                afx_instance_replace(victim->instance, split->flow, &instance);
            if (result == 0) {
                afx_sfx_counts.steals++;
                voice_free(victim);
            }
        }
    }
    if (result == -AFX_IPC_FULL || result == -AFX_BUSY) {
        if (!passed(now, voice->born + START_WAIT_MS)) {
            return BLOCKED;
        }
    }
    if (result != 0) {
        afx_sfx_counts.dropped++;
        voice_free(voice);
        return result == -AFX_IPC_FULL || result == -AFX_BUSY ? BLOCKED : GO_ON;
    }
    voice->instance = instance;
    voice->state = VOICE_ON;
    voice->send |= SEND_ALL;
    if (!(split->flags & SPLIT_LOOPS)) {
        uint32_t end = now + sample_ms(split, voice_cents(voice));

        voice->end = end != 0 ? end : 1;
    }
    return voice_patch(voice);
}

void afx_sfx_frame(void)
{
    uint32_t now = now_ms();
    uint32_t count = 0;
    int blocked = 0;
    int i;

    set_up_once();
    /* first the voices whose time is up, whose channels the starts may take */
    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && voice->state != VOICE_START &&
            voice->end != 0 && passed(now, voice->end)) {
            voice_stop(voice);
        }
    }
    for (i = 0; i < VOICES && !blocked; i++) {
        struct voice *voice = &voices[i];

        if (voice->state == VOICE_START) {
            blocked = voice_start(voice, now) == BLOCKED;
        } else if (voice->state != VOICE_FREE && voice->send != 0) {
            blocked = voice_patch(voice) == BLOCKED;
        }
    }
    for (i = 0; i < VOICES; i++) {
        count += voices[i].state != VOICE_FREE;
    }
    afx_sfx_counts.voices = count;
    if (count > afx_sfx_counts.voices_most) {
        afx_sfx_counts.voices_most = count;
    }
}

/* whether the program bank's tables lie within its size bytes, and its
 * layers hold SPLITS_MOST splits or fewer */
static int programs_valid(const uint8_t *data, uint32_t size)
{
    uint32_t count;
    uint32_t table;
    uint32_t curves;
    uint32_t splits = 0;
    uint32_t p;

    if (size < BANK_HEADER || memcmp(data, "SMPB", 4) != 0) {
        return 0;
    }
    count = afx_read32(data + BANK_PROGRAM_COUNT);
    table = afx_read32(data + BANK_PROGRAMS);
    curves = afx_read32(data + BANK_CURVE_COUNT);
    if (count > PROGRAMS_MOST || !afx_range(table, count * 4, size) ||
        curves > CURVES_MOST ||
        (curves != 0 &&
         !afx_range(afx_read32(data + BANK_CURVES), curves * CURVE, size))) {
        return 0;
    }
    for (p = 0; p < count; p++) {
        uint32_t program = afx_read32(data + table + 4 * p);
        uint32_t layer;

        if (program == 0) {
            continue;
        }
        if (!afx_range(program, LAYERS * 4, size)) {
            return 0;
        }
        for (layer = 0; layer < LAYERS; layer++) {
            uint32_t head = afx_read32(data + program + 4 * layer);
            uint32_t n;

            if (head == 0) {
                continue;
            }
            if (!afx_range(head, LAYER_HEAD, size)) {
                return 0;
            }
            n = afx_read32(data + head);
            if (n > SPLITS_IN_LAYER_MOST ||
                !afx_range(afx_read32(data + head + LAYER_SPLITS), n * SPLIT,
                           size)) {
                return 0;
            }
            splits += n;
        }
    }
    return splits <= SPLITS_MOST;
}

/* the bytes of sample a split's registers name: its loop's end, in its
 * format */
static uint32_t split_sample_bytes(uint16_t control, uint16_t loop_end)
{
    uint32_t format = (control >> CONTROL_FORMAT_SHIFT) & CONTROL_FORMAT;
    uint32_t bytes = format == FORMAT_PCM16  ? 2U * loop_end
                     : format == FORMAT_PCM8 ? loop_end
                                             : (loop_end + 1U) / 2;

    return bytes != 0 ? bytes : 1;
}

/* the flow that plays the split's registers on one channel, and parks. the
 * activation's patches take the place of its pitch, level and pan, and its
 * one lane, muted, releases it. AICAflow plays no noise: a flow relocates
 * each setup's sample */
static int split_flow(const afx_bank_t *bank, const uint8_t *registers,
                      afx_asset_t *out)
{
    enum {
        RELOCATIONS = AFX_FILE_HEADER_BYTES,
        IMAGE = 96,
        LANE_MAP = 4,
        STREAM = AFX_SETUP_BYTES + LANE_MAP,
        STREAM_ROOM = 16,
        FILE_BYTES = IMAGE + STREAM + STREAM_ROOM
    };
    uint8_t file[FILE_BYTES];
    uint8_t *image = file + IMAGE;
    uint8_t *stream = image + STREAM;
    uint16_t control = afx_read16(registers);
    uint32_t address =
        (uint32_t)(control & CONTROL_ADDRESS) << 16 | afx_read16(registers + 2);
    uint32_t sample = split_sample_bytes(control, afx_read16(registers + 6));
    uint32_t stream_bytes = 0;
    uint32_t written;
    afx_event_t event = {0};
    afx_file_header_t header = {0};
    afx_file_header_t checked;
    afx_validation_profile_t profile;
    uint32_t total;

    if ((control & CONTROL_NOISE) || !afx_range(address, sample, bank->bytes)) {
        return -AFX_BAD_SAMPLE;
    }
    /* the lane map, after the setup, puts the channel on lane 0 */
    memset(file, 0, sizeof(file));
    memcpy(image, registers, AFX_SETUP_BYTES);
    afx_write16(image, (uint16_t)(control & ~CONTROL_KEY));
    afx_write32(file + RELOCATIONS, 0);
    afx_write32(file + RELOCATIONS + 4, address);
    afx_write32(file + RELOCATIONS + 8, sample);
    event.opcode = AFX_OP_NOTE;
    if (afx_encode_event(stream, STREAM_ROOM, &event, NULL, &written) != 0) {
        return -AFX_BAD_FORMAT;
    }
    stream_bytes += written;
    event.opcode = AFX_OP_PARK;
    if (afx_encode_event(stream + stream_bytes, STREAM_ROOM - stream_bytes,
                         &event, NULL, &written) != 0) {
        return -AFX_BAD_FORMAT;
    }
    stream_bytes += written;
    total = IMAGE + STREAM + stream_bytes;
    header.magic = AFX_FILE_MAGIC;
    header.abi = AFX_FILE_VERSION;
    header.total_size = total;
    header.flags = AFX_FLAG_CONTROLLED | AFX_FLAG_LANES;
    header.image_offset = IMAGE;
    header.image_size = STREAM + stream_bytes;
    header.stream_offset = STREAM;
    header.stream_size = stream_bytes;
    header.control_id = afx_control_id(image, header.image_size);
    header.setup_count = 1;
    header.bank_id_low = bank->id.low;
    header.bank_id_high = bank->id.high;
    header.relocations_offset = RELOCATIONS;
    header.relocation_count = 1;
    header.required_channels = 1;
    header.tick_rate_num = 1000;
    header.tick_rate_den = 1;
    afx_encode_header(file, &header);
    /* a library built without AFX_VALIDATE_ASSETS trusts the work profile */
    if (afx_file_validate_profile(file, total, &checked, &profile) != 0) {
        return -AFX_BAD_FORMAT;
    }
    header.work_profile =
        AFX_WORK_PROFILE(profile.peak_commands, profile.peak_register_writes);
    afx_encode_header(file, &header);
    return afx_bank_flow_upload(bank, file, total, out);
}

/* free the bank's tables and the flows it owns */
static void programs_free(struct programs *programs)
{
    uint32_t i;

    for (i = 0; programs->splits != NULL && i < programs->split_count; i++) {
        const struct split *split = &programs->splits[i];

        if (!(split->flags & SPLIT_OWNS_FLOW)) {
            continue;
        }
        /* a flow an instance still holds goes once AICAflow recycles it */
        if (afx_asset_free(split->flow) != 0) {
            (void)afx_asset_release(split->flow);
        }
        afx_sfx_counts.flows--;
    }
    free(programs->layers);
    free(programs->splits);
    free(programs->curves);
    memset(programs, 0, sizeof(*programs));
    programs->number = -1;
}

/* read split s of the bank at registers into the tables, sharing the flow of
 * an earlier split of the same registers */
static void split_read(struct programs *programs, const uint8_t *data,
                       const uint32_t *offsets, uint32_t s)
{
    const uint8_t *registers = data + offsets[s];
    struct split *split = &programs->splits[s];
    uint32_t earlier;
    uint16_t control = afx_read16(registers);
    uint16_t direct = afx_read16(registers + 2 * AFX_FIELD_DIRECT);
    /* the direct level manatee.drv sets: the game never moves a port's own
     * direct level from 0 */
    int level = afx_sfx_driver_level(
        (direct >> DIRECT_QUARTERS_SHIFT) & LEVEL_QUARTERS, 0);

    split->env_dr = afx_read16(registers + 2 * AFX_FIELD_ENV_DR);
    split->pitch = afx_read16(registers + 2 * AFX_FIELD_PITCH);
    split->direct =
        (uint16_t)(level << DIRECT_LEVEL_SHIFT | (direct & DIRECT_PAN));
    split->mix = afx_read16(registers + 2 * AFX_FIELD_MIX);
    split->dsp_send = (uint8_t)afx_read16(registers + 2 * AFX_FIELD_DSP_SEND);
    split->loop_end = afx_read16(registers + 2 * AFX_FIELD_LOOP_END);
    split->key_low = registers[SPLIT_KEY_LOW];
    split->key_high = registers[SPLIT_KEY_HIGH];
    split->velocity_low = registers[SPLIT_VELOCITY_LOW];
    split->velocity_high = registers[SPLIT_VELOCITY_HIGH];
    split->base = registers[SPLIT_BASE];
    split->fine = (int8_t)registers[SPLIT_FINE];
    split->curve = registers[SPLIT_CURVE];
    split->flags = (control & CONTROL_LOOP) ? SPLIT_LOOPS : 0;
    split->flow = AFX_ASSET_INVALID;
    for (earlier = 0; earlier < s; earlier++) {
        const uint8_t *other = data + offsets[earlier];

        if (afx_read16(other + 2) == afx_read16(registers + 2) &&
            ((afx_read16(other) ^ control) & ~CONTROL_KEY) == 0 &&
            memcmp(other + 4, registers + 4, AFX_SETUP_BYTES - 4) == 0) {
            split->flow = programs->splits[earlier].flow;
            break;
        }
    }
    if (split->flow == AFX_ASSET_INVALID && earlier == s) {
        if (split_flow(&programs->bank, registers, &split->flow) == 0) {
            split->flags |= SPLIT_OWNS_FLOW;
            afx_sfx_counts.flows++;
        } else {
            split->flow = AFX_ASSET_INVALID;
        }
    }
    if (split->flow == AFX_ASSET_INVALID) {
        afx_sfx_counts.bad_splits++;
    }
}

/* the splits of a valid bank's layers, all together, and where offsets
 * isn't null, the offset of each there */
static uint32_t programs_count_splits(const uint8_t *data, uint32_t *offsets)
{
    uint32_t count = afx_read32(data + BANK_PROGRAM_COUNT);
    uint32_t table = afx_read32(data + BANK_PROGRAMS);
    uint32_t splits = 0;
    uint32_t p;

    for (p = 0; p < count; p++) {
        uint32_t program = afx_read32(data + table + 4 * p);
        uint32_t layer;

        for (layer = 0; program != 0 && layer < LAYERS; layer++) {
            uint32_t head = afx_read32(data + program + 4 * layer);
            uint32_t n = head != 0 ? afx_read32(data + head) : 0;
            uint32_t first =
                head != 0 ? afx_read32(data + head + LAYER_SPLITS) : 0;
            uint32_t s;

            for (s = 0; offsets != NULL && s < n; s++) {
                offsets[splits + s] = first + s * SPLIT;
            }
            splits += n;
        }
    }
    return splits;
}

int afx_sfx_programs_attach(int number, const void *data, uint32_t size,
                            afx_asset_t asset)
{
    const uint8_t *bank = data;
    struct programs *programs;
    uint32_t *offsets;
    uint32_t count;
    uint32_t splits;
    uint32_t p;
    uint32_t s = 0;
    int i;

    set_up_once();
    afx_sfx_programs_detach(number);
    if (number < 0 || data == NULL || asset == AFX_ASSET_INVALID ||
        !programs_valid(bank, size)) {
        return -1;
    }
    programs = programs_find(-1);
    if (programs == NULL) {
        return -1;
    }
    count = afx_read32(bank + BANK_PROGRAM_COUNT);
    splits = programs_count_splits(bank, NULL);
    programs->program_count = count;
    programs->split_count = splits;
    programs->curve_count = afx_read32(bank + BANK_CURVE_COUNT);
    programs->layers = malloc(count * LAYERS * sizeof(struct layer) + 1);
    programs->splits = malloc(splits * sizeof(struct split) + 1);
    programs->curves = malloc(programs->curve_count * CURVE + 1);
    offsets = malloc(splits * sizeof(uint32_t) + 1);
    if (programs->layers == NULL || programs->splits == NULL ||
        programs->curves == NULL || offsets == NULL) {
        free(offsets);
        programs->split_count = 0;
        programs_free(programs);
        return -1;
    }
    memset(programs->layers, 0, count * LAYERS * sizeof(struct layer));
    memset(programs->splits, 0, splits * sizeof(struct split));
    if (programs->curve_count != 0) {
        memcpy(programs->curves, bank + afx_read32(bank + BANK_CURVES),
               programs->curve_count * CURVE);
    }
    (void)programs_count_splits(bank, offsets);
    programs->bank.asset = asset;
    programs->bank.id = bank_identity(bank, size);
    programs->bank.bytes = afx_asset_size(asset);
    programs->number = number;
    /* the asset table holds every flow at once, so it doesn't move in the
     * heap while they upload */
    (void)afx_asset_reserve(afx_sfx_counts.flows + splits + 32);
    for (p = 0; p < count; p++) {
        uint32_t program =
            afx_read32(bank + afx_read32(bank + BANK_PROGRAMS) + 4 * p);
        uint32_t layer;

        for (layer = 0; program != 0 && layer < LAYERS; layer++) {
            uint32_t head = afx_read32(bank + program + 4 * layer);
            struct layer *to = &programs->layers[p * LAYERS + layer];
            uint32_t n;

            if (head == 0) {
                continue;
            }
            n = afx_read32(bank + head);
            to->first = (uint16_t)s;
            to->count = (uint8_t)n;
            to->bend_up = bank[head + LAYER_BEND_UP] != 0
                              ? bank[head + LAYER_BEND_UP]
                              : BEND_DEFAULT;
            to->bend_down = bank[head + LAYER_BEND_DOWN] != 0
                                ? bank[head + LAYER_BEND_DOWN]
                                : BEND_DEFAULT;
            for (i = 0; i < (int)n; i++, s++) {
                split_read(programs, bank, offsets, s);
            }
        }
    }
    free(offsets);
    return 0;
}

void afx_sfx_programs_detach(int number)
{
    struct programs *programs;
    afx_instance_t stopped[VOICES];
    int count = 0;
    uint32_t began;
    uint32_t i;

    set_up_once();
    programs = programs_find(number);
    if (programs == NULL || number < 0) {
        return;
    }
    /* the sequences' flows that play from the bank go first */
    afx_sequences_programs_detach(&programs->bank);
    for (i = 0; i < VOICES; i++) {
        struct voice *voice = &voices[i];

        if (voice->state != VOICE_FREE && voice->programs == programs) {
            if (voice->instance != 0) {
                stopped[count++] = voice->instance;
            }
            voice_stop(voice);
        }
    }
    /* AICAflow keeps a flow while an instance of it lives */
    began = now_ms();
    for (;;) {
        int alive = 0;
        int k;

        for (k = 0; k < count; k++) {
            afx_instance_status_t status;

            if (afx_instance_status(stopped[k], &status) !=
                -AFX_STALE_GENERATION) {
                alive++;
            }
        }
        if (alive == 0 || passed(now_ms(), began + DETACH_WAIT_MS)) {
            break;
        }
        afx_shinobi_poll();
    }
    programs_free(programs);
}

const afx_bank_t *afx_sfx_programs_bank(uint32_t low, uint32_t high)
{
    int i;

    set_up_once();
    for (i = 0; i < BANKS; i++) {
        const struct programs *programs = &program_banks[i];

        if (programs->number >= 0 && programs->bank.id.low == low &&
            programs->bank.id.high == high) {
            return &programs->bank;
        }
    }
    return NULL;
}

int afx_sfx_sequences_attach(int number, const void *data, uint32_t size)
{
    struct sequences *sequences;

    set_up_once();
    /* the flows of the bank's sequences go with it */
    afx_sequences_bank_detach(number);
    sequences = sequences_find(number);
    if (sequences != NULL) {
        free(sequences->data);
        sequences->data = NULL;
        sequences->number = -1;
    }
    if (data == NULL || size < SEQUENCE_BANK_HEADER ||
        memcmp(data, "SMSB", 4) != 0) {
        return -1;
    }
    sequences = sequences_find(-1);
    if (sequences == NULL) {
        return -1;
    }
    sequences->data = malloc(size);
    if (sequences->data == NULL) {
        return -1;
    }
    memcpy(sequences->data, data, size);
    sequences->size = size;
    sequences->number = number;
    return 0;
}

void afx_sfx_sequence_start(int port, int bank, int number)
{
    const struct sequences *sequences;
    const uint8_t *data;
    uint32_t size;
    uint32_t at;
    int events;

    set_up_once();
    sequences = sequences_find(bank);
    if (sequences == NULL || port < 0 || port >= SFX_PORTS || number < 0 ||
        bank < 0) {
        return;
    }
    data = sequences->data;
    size = sequences->size;
    if ((uint32_t)number >= afx_read32(data + SEQUENCE_COUNT) ||
        !afx_range(SEQUENCE_BANK_HEADER + 4 * (uint32_t)number, 4, size)) {
        return;
    }
    at = afx_read32(data + SEQUENCE_BANK_HEADER + 4 * number);
    if (!afx_range(at, SEQUENCE_HEADER, size) ||
        memcmp(data + at, "SMSD", 4) != 0) {
        return;
    }
    at += SEQUENCE_HEADER;
    for (events = 0; at < size && events < SEQUENCE_EVENTS_MOST; events++) {
        uint32_t c = data[at];
        uint32_t room = size - at;
        uint32_t used;

        if (c < MIDI_NOTE_OFF) {
            used =
                3 + (c & NOTE_LONG_GATE ? 2 : 1) + (c & NOTE_LONG_STEP ? 2 : 1);
        } else if ((c & MIDI_KIND) == MIDI_CONTROL && room >= 4) {
            controller(port, (int)(c & MIDI_CHANNEL), data[at + 1] & MIDI_DATA,
                       data[at + 2] & MIDI_DATA);
            used = 4;
        } else if ((c & MIDI_KIND) == MIDI_PROGRAM && room >= 3) {
            channels[port][c & MIDI_CHANNEL].program = data[at + 1] & MIDI_DATA;
            used = 3;
        } else if (c == EVENT_TEMPO) {
            used = 4;
        } else if (c == EVENT_SKIP) {
            used = 3;
        } else {
            /* the end, or an event of no known length */
            break;
        }
        if (used > room) {
            break;
        }
        at += used;
    }
}

void afx_sfx_shutdown(void)
{
    int i;

    set_up_once();
    afx_sequences_shutdown();
    for (i = 0; i < BANKS; i++) {
        if (program_banks[i].number >= 0) {
            afx_sfx_programs_detach(program_banks[i].number);
        }
        free(sequence_banks[i].data);
        sequence_banks[i].data = NULL;
        sequence_banks[i].number = -1;
    }
    for (i = 0; i < VOICES; i++) {
        voice_stop(&voices[i]);
    }
    channels_reset();
    memset(port_effects, 0, sizeof(port_effects));
    mono = 0;
    master_fall = 0;
}
