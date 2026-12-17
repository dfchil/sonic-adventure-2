/* the effects' check (sfx.h), on the PC over AICAflow's software sound chip:
 * a program bank and a sequence bank built here, in the sound library's
 * layout, played by MIDI, a sequence's flow file (sequences.h), and the
 * chip's channels read back. aicaflow.mk's check goal builds it with its
 * main() renamed to check_main() */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/aicaflow_sound.h>
#include <engine/dc/aicaflow/sequences.h>
#include <engine/dc/aicaflow/sfx.h>

#include <aica.h>
#include <aicaflow/codec.h>
#include <aicaflow/format.h>
#include <aicaflow/host.h>
#include <aicaflow/stream.h>
#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* AICAflow's software sound chip */
#include "host_chip.h"

#define BANK_NUMBER 5
#define SEQUENCE_BANK_NUMBER 2
#define SEQUENCE_NUMBER 49
/* the chip's registers as the SH-4 reads them, and a channel's stride */
#define REGISTERS 0xa0700000U
#define CHANNEL_STRIDE 0x80
#define EG_RELEASE 3

/* the program bank: its header, three programs, the layers and splits, one
 * curve, and two samples of 16 bits, the first looping */
enum {
    PROGRAMS = 0x30,
    PROGRAM0 = 0x40,
    PROGRAM1 = 0x58,
    PROGRAM2 = 0x70,
    LAYER0 = 0x88,
    LAYER1A = 0x98,
    LAYER1B = 0xa8,
    LAYER2 = 0xb8,
    SPLITS = 0xc8, /* A, B, A again, C, out of the bank, noise */
    CURVES = SPLITS + 6 * 0x30,
    SAMPLE_A = 0x400,
    SAMPLE_A_FRAMES = 1024,
    SAMPLE_B = SAMPLE_A + 2 * SAMPLE_A_FRAMES,
    SAMPLE_B_FRAMES = 2205, /* 50 ms */
    BANK_BYTES = SAMPLE_B + 2 * SAMPLE_B_FRAMES,
    /* the release rate of A, and the key rate scaling that scales nothing */
    RELEASE_RATE = 24,
    KRS_NONE = 15,
    /* C's total level, and the one manatee.drv plays it at: what the level
     * leaves of 256 multiplies the note's linear level, which its table at
     * 0x4f70 turns into the chip's */
    LEVEL_C = 0x20,
    LEVEL_C_PLAYED = 10,
    LEVEL_FULL = 15,
    /* C's own pan: 5 steps right. its direct level and its send of
     * level 7 to the DSP's input 2, and those manatee.drv's table of levels
     * plays them at, at a port's effect level of 0 */
    PAN_C = 5,
    DIRECT_C = 8,
    SEND_C = 0x72,
    DIRECT_C_PLAYED = 10,
    SEND_C_PLAYED = 0xa2,
    /* the effect level the cart race sets in the open, which silences a
     * send */
    EFFECT_OPEN = -127
};

/* the flow file: its head and one record, the flow at FLOW_AT, which keys a
 * note of FLOW_FRAMES of sample B on for FLOW_TICKS milliseconds, and its
 * file's parts: the relocation and the image after the head, where its one
 * channel's lane, 0, follows the setup, as afx_mlt writes it */
enum {
    FLOW_AT = 32,
    FLOW_LANES = 4,
    FLOW_FRAMES = 1000,
    FLOW_TICKS = 200,
    FLOW_RELEASE_TICKS = 50,
    FLOW_RELOCATION = 80,
    FLOW_IMAGE = 96,
    FLOW_PORT = 3
};

/* the song file: one song, sequence SONG_NUMBER, as afx_mlt makes a sequence
 * that loops forever: section 0 plays the flow's note and waits out its
 * release, and section 1, the loop, waits SONG_LOOP_TICKS with nothing in
 * it. its relocation and image after the head, and in the image, its setup,
 * lane map, sections, order and streams */
enum {
    SONG_NUMBER = 50,
    SONG_LOOP_TICKS = 100,
    SONG_RELOCATION = 96,
    SONG_IMAGE = 128,
    SONG_SETUP = 32,
    SONG_SECTIONS = SONG_SETUP + AFX_SETUP_BYTES + FLOW_LANES,
    SONG_ORDER = SONG_SECTIONS + 2 * AFX_SONG_SECTION_BYTES,
    SONG_STREAMS = SONG_ORDER + 4
};

static uint8_t bank[BANK_BYTES];
static uint8_t sequences[16 + 4 * 50 + 64];
static uint8_t flows[FLOW_AT + 256];
static uint8_t songs[FLOW_AT + 512];
static int failures;

static void put16(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *at, uint32_t value)
{
    put16(at, value);
    put16(at + 2, value >> 16);
}

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

/* a split at the bank's offset at, of the sample at sample of frames, for
 * keys low to high from its note base */
static void split(uint32_t at, uint32_t control, uint32_t sample,
                  uint32_t frames, uint32_t level, int low, int high, int base)
{
    uint8_t *registers = bank + at;

    put16(registers + 2 * AFX_FIELD_CONTROL, control | (sample >> 16 & 0x7f));
    put16(registers + 2 * AFX_FIELD_SAMPLE_LOW, sample & 0xffff);
    put16(registers + 2 * AFX_FIELD_LOOP_END, frames);
    put16(registers + 2 * AFX_FIELD_ENV_AD, 31);
    put16(registers + 2 * AFX_FIELD_ENV_DR, RELEASE_RATE | KRS_NONE << 10);
    put16(registers + 2 * AFX_FIELD_DIRECT, LEVEL_FULL << 8);
    /* the filter off, and the level */
    put16(registers + 2 * AFX_FIELD_MIX, level << 8 | 0x20);
    registers[0x24] = (uint8_t)low;
    registers[0x25] = (uint8_t)high;
    registers[0x26] = (uint8_t)base;
}

static void layer(uint32_t at, uint32_t count, uint32_t first)
{
    put32(bank + at, count);
    put32(bank + at + 4, first);
}

static void bank_build(void)
{
    uint32_t i;

    memcpy(bank, "SMPB", 4);
    put32(bank + 0x10, PROGRAMS);
    put32(bank + 0x14, 3);
    put32(bank + 0x18, CURVES);
    put32(bank + 0x1c, 1);
    put32(bank + PROGRAMS, PROGRAM0);
    put32(bank + PROGRAMS + 4, PROGRAM1);
    put32(bank + PROGRAMS + 8, PROGRAM2);
    put32(bank + PROGRAM0, LAYER0);
    put32(bank + PROGRAM1, LAYER1A);
    put32(bank + PROGRAM1 + 4, LAYER1B);
    put32(bank + PROGRAM2, LAYER2);
    layer(LAYER0, 2, SPLITS);
    layer(LAYER1A, 1, SPLITS + 2 * 0x30);
    layer(LAYER1B, 1, SPLITS + 3 * 0x30);
    layer(LAYER2, 2, SPLITS + 4 * 0x30);
    split(SPLITS, 0x200, SAMPLE_A, SAMPLE_A_FRAMES, 0, 0, 59, 48);
    split(SPLITS + 0x30, 0, SAMPLE_B, SAMPLE_B_FRAMES, 0, 60, 127, 60);
    split(SPLITS + 2 * 0x30, 0x200, SAMPLE_A, SAMPLE_A_FRAMES, 0, 0, 127, 48);
    split(SPLITS + 3 * 0x30, 0x200, SAMPLE_A, SAMPLE_A_FRAMES, LEVEL_C, 0, 127,
          48);
    put16(bank + SPLITS + 3 * 0x30 + 2 * AFX_FIELD_DIRECT,
          DIRECT_C << 8 | PAN_C);
    put16(bank + SPLITS + 3 * 0x30 + 2 * AFX_FIELD_DSP_SEND, SEND_C);
    split(SPLITS + 4 * 0x30, 0, BANK_BYTES, 16, 0, 0, 63, 48);
    split(SPLITS + 5 * 0x30, 0x400, 0, 16, 0, 64, 127, 48);
    for (i = 0; i < 128; i++) {
        bank[CURVES + i] = (uint8_t)i;
    }
    for (i = 0; i < SAMPLE_A_FRAMES + SAMPLE_B_FRAMES; i++) {
        put16(bank + SAMPLE_A + 2 * i, i & 32 ? 0x4000 : 0xc000);
    }
}

/* a sequence bank of 50 sequences, each the one that sets channel 5's bank
 * and program, with a note and a tempo between */
static void sequences_build(void)
{
    /* an event a row, which clang-format would pack */
    /* clang-format off */
    static const uint8_t events[] = {
        0xb5, 0x00, BANK_NUMBER, 0x00, /* bank */
        0x84, 0x00, 0x10, 0x00, /* tempo */
        0x05, 0x30, 0x7f, 0x10, 0x00, /* a note, skipped */
        0x35, 0x30, 0x7f, 0x00, 0x10, 0x00, 0x00, /* one with longer times */
        0xc5, 0x83, 0x00, 0x83, /* long step ending in an end byte */
        0x45, 0x3c, 0x63, 0x00, 0x00, 0x7d, 0x00, /* three-byte gate */
        0x8c, 0xe5, 0x40, 0x00, /* step prefix and pitch bend */
        0xc5, 0x01, 0x00, /* program 1 */
        0x83 /* the end */
    };
    /* clang-format on */
    uint32_t at = 16 + 4 * 50;
    uint32_t i;

    memcpy(sequences, "SMSB", 4);
    put32(sequences + 12, 50);
    for (i = 0; i < 50; i++) {
        put32(sequences + 16 + 4 * i, at);
    }
    memcpy(sequences + at, "SMSD", 4);
    memcpy(sequences + at + 12, events, sizeof(events));
}

/* AICAforge's identity of the bank, as sfx.c must give it */
static void bank_identity(uint32_t *low, uint32_t *high)
{
    uint32_t i;

    *low = 2166136261U;
    *high = 2166136261U ^ 0x9e3779b9U;
    for (i = 0; i < BANK_BYTES; i++) {
        *low = (*low ^ bank[i]) * 16777619U;
        *high = (*high ^ bank[i]) * 16777619U;
    }
}

/* encode the event at at of file, room bytes, and return where the next
 * goes: a NOTE or KEYOFF on channel 0, a wait of wait ticks, or a NEXT of a
 * continue join */
static uint32_t file_event(uint8_t *file, uint32_t room, uint32_t at,
                           uint8_t opcode, uint32_t wait)
{
    afx_event_t event = {0};
    uint32_t written = 0;

    event.opcode = opcode;
    event.wait = wait;
    event.join = AFX_JOIN_CONTINUE;
    check(afx_encode_event(file + at, room - at, &event, NULL, &written) ==
              AFX_OK,
          "flow event");
    return at + written;
}

static uint32_t flow_event(uint32_t at, uint8_t opcode, uint32_t wait)
{
    return file_event(flows, sizeof(flows), at, opcode, wait);
}

/* sample B's registers, as the flow and the song set them up */
static void setup_build(uint8_t *setup)
{
    put16(setup + 2 * AFX_FIELD_CONTROL, SAMPLE_B >> 16);
    put16(setup + 2 * AFX_FIELD_SAMPLE_LOW, SAMPLE_B & 0xffff);
    put16(setup + 2 * AFX_FIELD_LOOP_END, FLOW_FRAMES - 1);
    put16(setup + 2 * AFX_FIELD_ENV_AD, 31);
    put16(setup + 2 * AFX_FIELD_ENV_DR, RELEASE_RATE | KRS_NONE << 10);
    put16(setup + 2 * AFX_FIELD_DIRECT, LEVEL_FULL << 8);
    put16(setup + 2 * AFX_FIELD_MIX, 0x20);
    put16(setup + 2 * AFX_FIELD_DSP_SEND, SEND_C_PLAYED);
}

/* a flow file of one flow, sequence SEQUENCE_NUMBER of the sequence bank,
 * bound to the bank of the identity low and high. it returns its bytes */
static uint32_t flows_build(uint32_t low, uint32_t high)
{
    uint8_t *afx = flows + FLOW_AT;
    uint8_t *setup = afx + FLOW_IMAGE;
    afx_file_header_t header = {0};
    uint32_t at;

    memset(flows, 0, sizeof(flows));
    setup_build(setup);
    put32(afx + FLOW_RELOCATION + 4, SAMPLE_B);
    put32(afx + FLOW_RELOCATION + 8, 2 * FLOW_FRAMES);
    at = FLOW_AT + FLOW_IMAGE + AFX_SETUP_BYTES + FLOW_LANES;
    at = flow_event(at, AFX_OP_NOTE, 0);
    at = flow_event(at, AFX_OP_WAIT8, FLOW_TICKS);
    at = flow_event(at, AFX_OP_KEYOFF, 0);
    at = flow_event(at, AFX_OP_WAIT8, FLOW_RELEASE_TICKS);
    at = flow_event(at, AFX_OP_END, 0);
    header.magic = AFX_FILE_MAGIC;
    header.abi = AFX_FILE_VERSION;
    header.total_size = at - FLOW_AT;
    header.flags = AFX_FLAG_MUSIC | AFX_FLAG_LANES;
    header.image_offset = FLOW_IMAGE;
    header.image_size = header.total_size - FLOW_IMAGE;
    header.stream_offset = AFX_SETUP_BYTES + FLOW_LANES;
    header.stream_size = header.image_size - header.stream_offset;
    header.control_id = afx_control_id(setup, header.image_size);
    header.setup_count = 1;
    header.bank_id_low = low;
    header.bank_id_high = high;
    header.relocations_offset = FLOW_RELOCATION;
    header.relocation_count = 1;
    header.required_channels = 1;
    header.tick_rate_num = 1000;
    header.tick_rate_den = 1;
    afx_encode_header(afx, &header);
    memcpy(flows, "SQF1", 4);
    put32(flows + 4, 1);
    flows[8] = SEQUENCE_BANK_NUMBER;
    flows[9] = SEQUENCE_NUMBER;
    put32(flows + 12, FLOW_AT);
    put32(flows + 16, header.total_size);
    return at;
}

/* the song file of one song, sequence SONG_NUMBER of the sequence bank,
 * bound to the bank of the identity low and high. it returns its bytes */
static uint32_t songs_build(uint32_t low, uint32_t high)
{
    uint8_t *afm = songs + FLOW_AT;
    uint8_t *image = afm + SONG_IMAGE;
    uint32_t room = sizeof(songs) - FLOW_AT - SONG_IMAGE;
    uint32_t loop;
    uint32_t end;

    memset(songs, 0, sizeof(songs));
    setup_build(image + SONG_SETUP);
    put32(afm + SONG_RELOCATION, SONG_SETUP);
    put32(afm + SONG_RELOCATION + 4, SAMPLE_B);
    put32(afm + SONG_RELOCATION + 8, 2 * FLOW_FRAMES);
    loop = file_event(image, room, SONG_STREAMS, AFX_OP_NOTE, 0);
    loop = file_event(image, room, loop, AFX_OP_WAIT8, FLOW_TICKS);
    loop = file_event(image, room, loop, AFX_OP_KEYOFF, 0);
    loop = file_event(image, room, loop, AFX_OP_WAIT8, FLOW_RELEASE_TICKS);
    loop = file_event(image, room, loop, AFX_OP_NEXT, 0);
    loop = file_event(image, room, loop, AFX_OP_END, 0);
    end = file_event(image, room, loop, AFX_OP_WAIT8, SONG_LOOP_TICKS);
    end = file_event(image, room, end, AFX_OP_NEXT, 0);
    end = file_event(image, room, end, AFX_OP_END, 0);
    put32(image + SONG_SECTIONS, SONG_STREAMS);
    put32(image + SONG_SECTIONS + 4, loop - SONG_STREAMS);
    put32(image + SONG_SECTIONS + 8, FLOW_TICKS + FLOW_RELEASE_TICKS);
    put32(image + SONG_SECTIONS + 12, loop);
    put32(image + SONG_SECTIONS + 16, end - loop);
    put32(image + SONG_SECTIONS + 20, SONG_LOOP_TICKS);
    put16(image + SONG_ORDER + 2, 1);
    put32(image, 2);
    put32(image + 4, 2);
    put32(image + 8, 1);
    put32(image + 12, SONG_SECTIONS);
    put32(image + 16, SONG_ORDER);
    put32(image + 20, SONG_STREAMS);
    put32(image + 24, end - SONG_STREAMS);
    put32(image + 28, 1);
    put32(afm, AFX_SONG_MAGIC);
    put32(afm + 4, AFX_SONG_VERSION);
    put32(afm + 8, SONG_IMAGE + end);
    put32(afm + 12, AFX_FLAG_MUSIC | AFX_FLAG_LANES);
    put32(afm + 16, SONG_IMAGE);
    put32(afm + 20, end);
    put32(afm + 24, 1);
    put32(afm + 28, SONG_RELOCATION);
    put32(afm + 36, low);
    put32(afm + 40, high);
    put32(afm + 44, 1);
    put32(afm + 52, 1000);
    put32(afm + 56, 1);
    put32(afm + 64, afx_control_id(image, end));
    memcpy(songs, "SQF1", 4);
    put32(songs + 4, 1);
    songs[8] = SEQUENCE_BANK_NUMBER;
    songs[9] = SONG_NUMBER;
    put32(songs + 12, FLOW_AT);
    put32(songs + 16, SONG_IMAGE + end);
    return FLOW_AT + SONG_IMAGE + end;
}

static uint32_t channel_word(int channel, int field)
{
    return g2_read_32(REGISTERS + channel * CHANNEL_STRIDE + field * 4) &
           0xffff;
}

/* the channels that sound the sample at address, the newest first found */
static int channel_of(uint32_t address, int skip)
{
    aica_t *chip = afx_host_debug_chip();
    int channel;

    for (channel = 0; channel < AICA_VOICES; channel++) {
        uint32_t control = channel_word(channel, AFX_FIELD_CONTROL);
        uint32_t sample = (control & 0x7f) << 16 |
                          channel_word(channel, AFX_FIELD_SAMPLE_LOW);

        if (chip->voice[channel].active && sample == address &&
            chip->voice[channel].eg_state != EG_RELEASE && skip-- == 0) {
            return channel;
        }
    }
    return -1;
}

static int channels_sounding(void)
{
    aica_t *chip = afx_host_debug_chip();
    int count = 0;
    int channel;

    for (channel = 0; channel < AICA_VOICES; channel++) {
        count += chip->voice[channel].active &&
                 chip->voice[channel].eg_state != EG_RELEASE;
    }
    return count;
}

/* the frames of milliseconds, as the main loop runs them */
static void run(uint32_t milliseconds)
{
    uint64_t start = timer_ms_gettime64();

    do {
        afx_shinobi_poll();
        afx_sfx_frame();
        afx_sequences_frame();
        thd_sleep(2);
    } while (timer_ms_gettime64() - start < milliseconds);
}

static void midi(int port, int status, int first, int second, int priority)
{
    afx_sfx_midi(port, (uint8_t)status, (uint8_t)first, (uint8_t)second,
                 (uint8_t)priority);
}

static int near(uint32_t value, uint32_t expected, uint32_t room)
{
    return value + room >= expected && value <= expected + room;
}

static void sdk_calls(void)
{
    SDMIDI handle = NULL;
    SDS_MIDI_MES message;
    SDS_MIDI_MES empty = {0};
    SDMEMBLK block;
    uint32_t unit[40] = {SDE_DATA_TYPE_MULTI_UNIT, 2, 3};
    uint32_t before = afx_mw_counts.uploads;
    int i;

    check(sdMidiOpenPort(NULL) == SDE_ERR_NOTHING &&
              sdMidiOpenPort(&handle) == SDE_ERR_NOTHING && handle,
          "open with and without output");
    check(sdMidiGetStat(handle, NULL) == SDE_ERR_PTR_NULL, "null status");
    check(sdMidiSetMes(handle, &message, 0x90, 60, 127) == SDE_ERR_NOTHING &&
              message.m_Member[0] == 127 && message.m_Member[1] == 60,
          "note");
    check(sdMidiSetMes(handle, &message, 0xa0, 55) == SDE_ERR_NOTHING &&
              message.m_Member[0] == 0 && message.m_Member[1] == 55,
          "pressure");
    check(sdMidiSetMes(handle, &message, 0xc0, 7) == SDE_ERR_NOTHING &&
              message.m_Member[1] == 7,
          "program");
    check(sdMidiSetMes(handle, &message, 0xf0) == SDE_ERR_NOTHING &&
              !memcmp(&message, &empty, sizeof(message)),
          "system status");

    /* A valid sample, an invalid sequence, and another sample. */
    for (i = 1; i <= 3; i++) {
        unit[8 * i] =
            i == 2 ? SDE_DATA_TYPE_MIDI_SEQ_BANK : SDE_DATA_TYPE_SHOT_BANK;
        unit[8 * i + 1] = i;
        unit[8 * i + 4] = 128;
        unit[8 * i + 5] = 32;
    }
    sdMemBlkCreate(&block);
    sdMemBlkSetPrm(block, unit, sizeof(unit) - 1, NULL, NULL);
    check(sdMultiUnitDownload(block) == SDE_ERR_PRM_ILLEGAL_VALUE &&
              afx_mw_counts.uploads == before,
          "preflight rejects a short bank");
    sdMemBlkSetPrm(block, unit, sizeof(unit), NULL, NULL);
    check(sdMultiUnitDownload(block) == SDE_ERR_DATA_ILLEGAL_TYPE &&
              afx_mw_counts.uploads == before + 1,
          "stop at the first bank failure");
    unit[12] = unit[13] = UINT32_MAX;
    unit[21] = 0;
    sdMemBlkSetPrm(block, unit, 0, NULL, NULL);
    check(sdMultiUnitDownload(block) == SDE_ERR_NOTHING &&
              afx_mw_counts.uploads == before + 2,
          "preserve absent banks");
    sdMemBlkDestroy(block);
}

int main(void)
{
    afx_asset_t asset = AFX_ASSET_INVALID;
    uint32_t address;
    uint32_t steals;
    int channel;
    int i;

    check(sdMidiOpenPort(NULL) == SDE_ERR_NO_INIT, "driver not started");
    check(sdLibInit(NULL, 0, 0) == SDE_ERR_NOTHING, "sdLibInit");
    sdk_calls();
    bank_build();
    sequences_build();
    check(afx_sample_bank_upload(bank, sizeof(bank), &asset) == 0,
          "bank upload");
    address = afx_asset_addr(asset);
    check(afx_sfx_programs_attach(BANK_NUMBER, bank, sizeof(bank), asset) == 0,
          "attach");
    /* A and B, A again by A's flow, C; the sample out of the bank and the
     * noise play nothing */
    check(afx_sfx_counts.flows == 3, "three flows");
    check(afx_sfx_counts.bad_splits == 2 && afx_sfx_counts.partial_banks == 1,
          "partial bank");
    /* Keep only program 2's invalid sample and noise. A bank with only
     * noise needs no sample flow, but one failed sample must fail the bank. */
    put32(bank + LAYER0, 0);
    put32(bank + LAYER1A, 0);
    put32(bank + LAYER1B, 0);
    check(afx_sfx_programs_attach(BANK_NUMBER + 1, bank, sizeof(bank), asset) !=
              0,
          "no playable splits");
    put16(bank + SPLITS + 4 * 0x30, 0x400);
    check(afx_sfx_programs_attach(BANK_NUMBER + 1, bank, sizeof(bank), asset) ==
              0,
          "noise needs no upload");
    afx_sfx_programs_detach(BANK_NUMBER + 1);
    bank_build();

    /* a note of A at its own pitch, at full level and the middle */
    midi(0, 0xb0, 0, BANK_NUMBER, 0);
    midi(0, 0xc0, 0, 0, 0);
    midi(0, 0xb0, 7, 127, 0);
    midi(0, 0x90, 48, 127, 1);
    run(20);
    channel = channel_of(address + SAMPLE_A, 0);
    check(channel >= 0, "A sounds");
    check(afx_sfx_counts.notes == 1 && afx_sfx_counts.voices == 1,
          "one note, one voice");
    if (channel >= 0) {
        check(channel_word(channel, AFX_FIELD_PITCH) == 0, "A's pitch");
        check(channel_word(channel, AFX_FIELD_MIX) == 0x0020, "A's level");
        check(channel_word(channel, AFX_FIELD_DIRECT) == 0x0f00, "A's pan");
        /* a full bend up: two semitones */
        midi(0, 0xe0, 127, 127, 0);
        midi(0, 0xb0, 10, 0, 0);
        midi(0, 0xb0, 7, 64, 0);
        run(10);
        check(near(channel_word(channel, AFX_FIELD_PITCH), 125, 2), "A bent");
        check(channel_word(channel, AFX_FIELD_DIRECT) == 0x0f1f, "A left");
        /* manatee.drv's table: 76 still the middle, 100 three steps right */
        midi(0, 0xb0, 10, 76, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_DIRECT) == 0x0f00, "A at 76");
        midi(0, 0xb0, 10, 100, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_DIRECT) == 0x0f03, "A at 100");
        midi(0, 0xb0, 10, 0, 0);
        /* the driver's table: a volume of 64 halves the linear level, 47
         * steps of the total level, and the game's 100 is 17 */
        check(channel_word(channel, AFX_FIELD_MIX) == 0x2f20, "A's volume");
        midi(0, 0xb0, 7, 100, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) == 0x1120, "A at 100");
        midi(0, 0xb0, 7, 64, 0);
        run(10);
        afx_sfx_mono(1);
        run(10);
        check(channel_word(channel, AFX_FIELD_DIRECT) == 0x0f00, "A mono");
        afx_sfx_mono(0);
        /* the master volume: 3 dB, 8 steps of the total level, a step */
        afx_sfx_master(13);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) == 0x3f20, "A at master 13");
        afx_sfx_master(0);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) == 0xff20, "A at master 0");
        afx_sfx_master(15);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) == 0x2f20, "A at master 15");
        midi(0, 0xe0, 0, 64, 0);
        midi(0, 0xb0, 10, 64, 0);
        midi(0, 0xb0, 7, 127, 0);
    }
    /* the note's end sounds A's release, and its voice ends once that has */
    midi(0, 0x80, 48, 0, 0);
    run(10);
    check(channel >= 0 &&
              afx_host_debug_chip()->voice[channel].eg_state == EG_RELEASE,
          "A releases");
    check(afx_sfx_counts.voices == 1, "A's voice in its release");
    run(150);
    check(afx_sfx_counts.voices == 0, "A's voice ends");

    /* B an octave up, which ends with its sample */
    midi(0, 0x90, 72, 127, 1);
    run(10);
    channel = channel_of(address + SAMPLE_B, 0);
    check(channel >= 0 && channel_word(channel, AFX_FIELD_PITCH) == 0x0800,
          "B an octave up");
    run(120);
    check(afx_sfx_counts.voices == 0, "B ends by itself");

    midi(0, 0x90, 72, 127, 1);
    for (i = 0; i < 20; i++) {
        midi(0, 0xe0, 0, i & 1 ? 64 : 72, 0);
        run(10);
    }
    check(afx_sfx_counts.voices == 0, "bends cannot renew a one-shot");
    i = (int)afx_sfx_counts.dropped;
    midi(0, 0x90, 48, 127, 1);
    thd_sleep(101);
    run(10);
    check(!afx_sfx_counts.voices && afx_sfx_counts.dropped == (uint32_t)i + 1,
          "a stale note never starts");

    /* every voice of priority 1, then two of priority 2, which take two of
     * them, and one of priority 0, which takes none */
    afx_sfx_limit(58);
    for (i = 0; i < 64; i++) {
        midi(1, 0xb0 | i % 16, 0, BANK_NUMBER, 0);
        midi(1, 0x90 | i % 16, 40 + i / 16, 100, 1);
    }
    run(20);
    check(afx_sfx_counts.voices == 58, "six channels reserved for streams");
    {
        afx_stream_config_t config = {.channels = 2,
                                      .rate_hz = 44100,
                                      .format = AFX_STREAM_PCM16,
                                      .ring_frames = 16384};
        afx_stream_t *streams[3] = {0};
        for (i = 0; i < 3; i++) {
            check(afx_stream_open(&config, &streams[i]) == 0 &&
                      afx_stream_start(streams[i]) == 0,
                  "stereo stream beside 58 voices");
        }
        for (i = 0; i < 3; i++) {
            if (streams[i]) {
                afx_stream_close(streams[i]);
            }
        }
    }
    steals = afx_sfx_counts.steals;
    midi(2, 0xb0, 0, BANK_NUMBER, 0);
    midi(2, 0xc0, 1, 0, 0);
    midi(2, 0xb0, 7, 127, 0);
    midi(2, 0x90, 48, 127, 2);
    run(20);
    check(afx_sfx_counts.steals == steals + 2, "two voices taken");
    channel = channel_of(address + SAMPLE_A, 0);
    for (i = 0; channel >= 0 && channel_word(channel, AFX_FIELD_MIX) !=
                                    (LEVEL_C_PLAYED << 8 | 0x20);
         i++) {
        channel = channel_of(address + SAMPLE_A, i + 1);
    }
    check(channel >= 0, "C sounds");
    /* C at its own pan, which the driver reads as 110, and the channel's pan
     * moves: 24 to the left of the middle takes it to 86, a step right */
    check(channel >= 0 &&
              (channel_word(channel, AFX_FIELD_DIRECT) & 0x1f) == PAN_C,
          "C's own pan");
    midi(2, 0xb0, 10, 40, 0);
    run(10);
    check(channel >= 0 && (channel_word(channel, AFX_FIELD_DIRECT) & 0x1f) == 1,
          "C's pan moved by its channel's");
    /* C's levels through the driver's table, which a pan keeps */
    check(channel >= 0 &&
              channel_word(channel, AFX_FIELD_DIRECT) >> 8 == DIRECT_C_PLAYED,
          "C's direct level");
    check(channel >= 0 &&
              channel_word(channel, AFX_FIELD_DSP_SEND) == SEND_C_PLAYED,
          "C's send");
    midi(2, 0xb0, 10, 64, 0);
    i = (int)afx_sfx_counts.dropped;
    midi(3, 0xb0, 0, BANK_NUMBER, 0);
    midi(3, 0x90, 48, 127, 0);
    run(10);
    check(afx_sfx_counts.dropped == (uint32_t)i + 1, "a note of 0 dropped");
    for (i = 0; i < 16; i++) {
        midi(1, 0xb0 | i, 123, 0, 0);
    }
    afx_sfx_port_stop(2);
    run(150);
    check(afx_sfx_counts.voices == 0 && channels_sounding() == 0,
          "every voice ends");

    /* the port's effect level in the open: a note that starts sends
     * nothing, and keeps that once the level comes back */
    afx_sfx_port_effect(2, EFFECT_OPEN);
    midi(2, 0x90, 48, 127, 2);
    run(20);
    channel = channel_of(address + SAMPLE_A, 0);
    for (i = 0; channel >= 0 && channel_word(channel, AFX_FIELD_MIX) !=
                                    (LEVEL_C_PLAYED << 8 | 0x20);
         i++) {
        channel = channel_of(address + SAMPLE_A, i + 1);
    }
    check(channel >= 0 && channel_word(channel, AFX_FIELD_DSP_SEND) ==
                              (SEND_C_PLAYED & 0x0f),
          "C sends nothing in the open");
    afx_sfx_port_effect(2, 0);
    run(10);
    check(channel >= 0 && channel_word(channel, AFX_FIELD_DSP_SEND) ==
                              (SEND_C_PLAYED & 0x0f),
          "C keeps its send");
    afx_sfx_port_stop(2);
    run(150);
    check(afx_sfx_counts.voices == 0, "C ends");

    /* the sequence sets port 2's channel 5 to program 1: two layers */
    check(afx_sfx_sequences_attach(SEQUENCE_BANK_NUMBER, sequences,
                                   sizeof(sequences)) == 0,
          "sequences attach");
    afx_sfx_sequence_start(2, SEQUENCE_BANK_NUMBER, SEQUENCE_NUMBER);
    i = (int)afx_sfx_counts.notes;
    midi(2, 0x95, 48, 127, 1);
    run(20);
    check(afx_sfx_counts.notes == (uint32_t)i + 1 && afx_sfx_counts.voices == 2,
          "the sequence's program");

    /* the sequence's flow, of a bank that isn't there, is left out. of the
     * bank's identity, it plays sample B, and the port plays while it does */
    check(afx_sequences_attach(flows, flows_build(1, 1)) == 0, "no such bank");
    check(afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER,
                             SEQUENCE_NUMBER) == 0,
          "no flow");
    {
        uint32_t low;
        uint32_t high;

        bank_identity(&low, &high);
        check(afx_sfx_programs_bank(low, high) != NULL, "the bank's identity");
        check(afx_sequences_attach(flows, flows_build(low, high)) == 1,
              "the flow attaches");
    }
    check(aicaflow_sound_flows(flows, 4) == -1 && afx_mw_counts.bad_files == 1,
          "no flow file");
    afx_sfx_limit(2);
    afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER, SEQUENCE_NUMBER);
    thd_sleep(1001);
    afx_sfx_limit(58);
    run(5);
    check(!afx_sequences_playing(FLOW_PORT), "a stale sequence never starts");
    {
        afx_asset_t twin = AFX_ASSET_INVALID;
        check(afx_sample_bank_upload(bank, sizeof(bank), &twin) == 0 &&
                  afx_sfx_programs_attach(BANK_NUMBER + 1, bank, sizeof(bank),
                                          twin) == 0,
              "duplicate bank");
        afx_sfx_programs_detach(BANK_NUMBER + 1);
        check(afx_asset_free(twin) == 0, "release duplicate bank");
    }
    check(afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER,
                             SEQUENCE_NUMBER) == 1,
          "the flow plays");
    run(20);
    channel = channel_of(address + SAMPLE_B, 0);
    check(channel >= 0 && afx_sequences_playing(FLOW_PORT), "the flow sounds");
    if (channel >= 0) {
        uint32_t level = channel_word(channel, AFX_FIELD_MIX);

        afx_sequences_volume(FLOW_PORT, -16);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) != level,
              "the port's volume");
        afx_sequences_volume(FLOW_PORT, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_MIX) == level, "its volume back");
    }
    /* the port's pan and pitch, as manatee.drv's table and 1/256 of a
     * semitone give them: hard right and 6 semitones up, 2 steps left and an
     * octave down, then still the middle, and the flow's pitch */
    if (channel >= 0) {
        uint32_t direct = channel_word(channel, AFX_FIELD_DIRECT);
        uint32_t pitch = channel_word(channel, AFX_FIELD_PITCH);

        afx_sequences_pan(FLOW_PORT, 127);
        afx_sequences_pitch(FLOW_PORT, 1536);
        run(10);
        check((channel_word(channel, AFX_FIELD_DIRECT) & 0x1f) == 15 &&
                  channel_word(channel, AFX_FIELD_PITCH) == 424,
              "the port's pan and pitch");
        afx_sequences_pan(FLOW_PORT, -32);
        afx_sequences_pitch(FLOW_PORT, -3072);
        run(10);
        check((channel_word(channel, AFX_FIELD_DIRECT) & 0x1f) == 0x12 &&
                  channel_word(channel, AFX_FIELD_PITCH) == 15U << 11,
              "left, and an octave down");
        afx_sequences_pan(FLOW_PORT, 15);
        afx_sequences_pitch(FLOW_PORT, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_DIRECT) == direct &&
                  channel_word(channel, AFX_FIELD_PITCH) == pitch,
              "its pan and pitch back");
    }
    /* the port's effect level moves the flow's send lane: the open silences
     * the send, and 0 gives it back as it was converted */
    if (channel >= 0) {
        check(channel_word(channel, AFX_FIELD_DSP_SEND) == SEND_C_PLAYED,
              "the flow's send");
        afx_sequences_effect(FLOW_PORT, EFFECT_OPEN);
        run(10);
        check(channel_word(channel, AFX_FIELD_DSP_SEND) ==
                  (SEND_C_PLAYED & 0x0f),
              "the flow's send in the open");
        afx_sequences_effect(FLOW_PORT, 0);
        run(10);
        check(channel_word(channel, AFX_FIELD_DSP_SEND) == SEND_C_PLAYED,
              "the flow's send back");
    }
    run(FLOW_TICKS + FLOW_RELEASE_TICKS + 100);
    check(!afx_sequences_playing(FLOW_PORT) &&
              channel_of(address + SAMPLE_B, 0) < 0,
          "the flow ends");
    /* a pan set before the flow starts is the note's */
    afx_sequences_pan(FLOW_PORT, -128);
    check(afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER,
                             SEQUENCE_NUMBER) == 1,
          "the flow again");
    run(20);
    channel = channel_of(address + SAMPLE_B, 0);
    check(channel >= 0 &&
              (channel_word(channel, AFX_FIELD_DIRECT) & 0x1f) == 0x1f,
          "the pan at the start");
    afx_sequences_pan(FLOW_PORT, 0);
    /* a pause stops the flow's note and holds its events, longer than the
     * flow's whole length: the port still plays. a continue goes on where
     * the flow stopped, without the note, and the flow ends as long after the
     * continue as it had left at the pause, about FLOW_TICKS +
     * FLOW_RELEASE_TICKS less the 20 ms it had played */
    afx_sequences_pause(FLOW_PORT, 1);
    run(50);
    check(channel_of(address + SAMPLE_B, 0) < 0 &&
              afx_sequences_playing(FLOW_PORT),
          "a pause stops the note");
    run(FLOW_TICKS + FLOW_RELEASE_TICKS + 100);
    check(afx_sequences_playing(FLOW_PORT), "the paused flow waits");
    afx_sequences_pause(FLOW_PORT, 0);
    run(100);
    check(afx_sequences_playing(FLOW_PORT) &&
              channel_of(address + SAMPLE_B, 0) < 0,
          "a continue goes on, without the note");
    run(FLOW_TICKS + FLOW_RELEASE_TICKS);
    check(!afx_sequences_playing(FLOW_PORT), "the continued flow ends");
    /* a play ends a pause, as sdMidiPlay does */
    afx_sequences_pause(FLOW_PORT, 1);
    check(afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER,
                             SEQUENCE_NUMBER) == 1,
          "a play while paused");
    run(20);
    check(channel_of(address + SAMPLE_B, 0) >= 0, "it plays at once");
    afx_sequences_stop(FLOW_PORT);
    run(20);
    afx_sequences_stop(FLOW_PORT);
    run(20);

    /* a song of a loop: its note, then a loop with nothing in it, which keeps
     * the port playing after the note, until a stop */
    {
        uint32_t low;
        uint32_t high;

        bank_identity(&low, &high);
        check(afx_sequences_attach(songs, songs_build(low, high)) == 1,
              "the song attaches");
    }
    check(afx_sequences_play(FLOW_PORT, SEQUENCE_BANK_NUMBER, SONG_NUMBER) == 1,
          "the song plays");
    run(20);
    check(channel_of(address + SAMPLE_B, 0) >= 0, "the song sounds");
    run(FLOW_TICKS + FLOW_RELEASE_TICKS + 3 * SONG_LOOP_TICKS);
    check(afx_sequences_playing(FLOW_PORT) &&
              channel_of(address + SAMPLE_B, 0) < 0,
          "its loop keeps the port");
    afx_sequences_stop(FLOW_PORT);
    run(20);
    check(!afx_sequences_playing(FLOW_PORT), "a stop ends the song");

    /* a detach while they play stops them, and the flow, and gives the bank
     * back */
    afx_sfx_programs_detach(BANK_NUMBER);
    run(20);
    check(!afx_sequences_playing(FLOW_PORT), "detach stops the flow");
    check(afx_sfx_counts.voices == 0 && channels_sounding() == 0,
          "detach stops");
    check(afx_sfx_counts.flows == 0, "detach frees the flows");
    check(afx_asset_free(asset) == 0, "the bank is free");
    i = (int)afx_sfx_counts.unplayed;
    midi(0, 0x90, 48, 127, 1);
    check(afx_sfx_counts.unplayed == (uint32_t)i + 1, "no bank, no note");

    sdSysFinish();
    printf("sfx: %u notes, %u steals, %u dropped\n",
           (unsigned)afx_sfx_counts.notes, (unsigned)afx_sfx_counts.steals,
           (unsigned)afx_sfx_counts.dropped);
    printf(failures == 0 ? "sfx: passed\n" : "sfx: %d failed\n", failures);
    return failures != 0;
}
