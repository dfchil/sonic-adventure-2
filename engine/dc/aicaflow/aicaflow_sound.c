/* the stand-ins for the SDK's sound library that aicaflow_sound.h names,
 * where dc.mk's AICAFLOW builds the game with AICAFLOW_SOUND.
 *
 * sdLibInit's stand-in starts AICAflow with its firmware in place of the
 * SDK's driver, which the game still reads but nothing starts. a download of
 * the game's sound banks, one at a time or by a multi unit, uploads each
 * bank's bytes to sound memory through AICAflow's synchronous DMA, as SDK's
 * did, though with interrupts open: the readout's sound page shows how long
 * each took. a program bank's effects then play by sfx.c, from the MIDI
 * messages the ports are sent. a sequence bank stays in main memory, where
 * a sequence's start sets its port's channels, and its notes play as the
 * flow that dc.mk converted from it (sequences.h), which the game's load of
 * the bank's file uploads too (aicaflow_sound_flows). a port plays while
 * its flow does, at the port's volume. the effect's program and output banks
 * stay in main memory too, translated into AICAflow's DSP programs, and
 * setting the effect installs one as AICAflow's DSP scene (fx_program.h).
 * the remaining calls do nothing */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/aicaflow_sound.h>
#include <engine/dc/aicaflow/fx_program.h>
#include <engine/dc/aicaflow/sequences.h>
#include <engine/dc/aicaflow/sfx.h>

#include <aicaflow/host.h>
#include <machine.h>
#include <platform_shim.h>

#include <sg_sd.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "engine/dc/port.h"

/* clang-format, which doesn't know #embed, would split its file name */
/* clang-format off */
static const uint8_t firmware[] = {
#embed <aicaflow.drv>
};
/* clang-format on */

/* how often aicaflow_sound_wait does the frame's work, in microseconds */
#define WAIT_MICRO 1000
/* the memory blocks the game sets up at once */
#define MEMORY_BLOCKS 8
/* the banks sound memory holds at once */
#define BANKS 64
/* the multi unit's version, as sd_multi_unit_download.c takes it */
#define MULTI_UNIT_VER 2
/* the master volume's most, which the sound library's command carries in
 * four bits */
#define MASTER_MOST 15
/* the data bytes of a MIDI message of one kind */
#define MES_KIND 0xf0
#define MES_SYSTEM 0xf0

/* the head of a multi unit, as sd_multi_unit_download.c reads it, and the
 * record of each bank it carries */
struct multi_unit_head {
    SDE_DATA_TYPE type;
    Uint8 ver;
    Uint8 unk_05[3];
    Sint32 num;
    Uint8 unk_0c[20];
};
struct multi_unit_bank {
    SDE_DATA_TYPE type;
    Sint32 bank;
    Sint32 adr; /* where the SDK put the bank: AICAflow places its own */
    Sint32 size;
    Sint32 data_ofs; /* where its data lies, in bytes from the unit's start */
    Sint32 data_size; /* the data's bytes, or 0 or less for none */
    Sint32 unk_18[2];
};

struct memory_block {
    Bool used;
    const void *data;
    Sint32 size;
};

/* a bank in sound memory: its type and number, and AICAflow's asset */
struct bank {
    SDE_DATA_TYPE type;
    Sint32 number;
    afx_asset_t asset;
};

/* what a MIDI port was last given */
struct port {
    Bool open;
    Bool paused; /* sdMidiPause's, until sdMidiContinue or a play */
    Sint8 vol;
    Sint8 pan;
    Sint8 fx_lev;
    Sint16 pitch;
};

static Bool started;
static struct memory_block memory_blocks[MEMORY_BLOCKS];
static struct bank banks[BANKS];
static SDHANDLE handles[SDD_MIDI_PORT_NUM];
static struct port ports[SDD_MIDI_PORT_NUM];

SDE_ERR afx_sdLibInit(void *wrk_ptr, Sint32 mem_blk_handle_max, Sint32 reserved)
{
    Uint32 began;
    int result;

    (void)wrk_ptr;
    (void)mem_blk_handle_max;
    (void)reserved;
    if (started) {
        return SDE_ERR_NOTHING;
    }
    began = (Uint32)afx_host_timer_ms_gettime64();
    result = afx_shinobi_init();
    if (result == 0) {
        result = afx_init(firmware, sizeof(firmware));
        if (result != 0) {
            afx_shinobi_exit();
        }
    }
    afx_mw_counts.init = result;
    afx_mw_counts.init_ms = (Uint32)afx_host_timer_ms_gettime64() - began;
    if (result != 0) {
        return SDE_ERR_DRV_PROBLEM;
    }
    started = TRUE;
    return SDE_ERR_NOTHING;
}

/* the SDK's driver: AICAflow runs in its place */
SDE_ERR afx_sdDrvInit(SDMEMBLK handle)
{
    (void)handle;
    return started ? SDE_ERR_NOTHING : SDE_ERR_NO_INIT;
}

SDE_ERR afx_sdSysSetSlotMax(Sint32 midi_slot_max, Sint32 shot_slot_max,
                            Sint32 pstm_slot_max)
{
    (void)midi_slot_max;
    (void)shot_slot_max;
    (void)pstm_slot_max;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSysFinish(void)
{
    if (started) {
        afx_sfx_shutdown();
        afx_shutdown();
        afx_shinobi_exit();
        started = FALSE;
    }
    return SDE_ERR_NOTHING;
}

/* the SDK's server runs in the vertical blank's interrupt, where AICAflow's
 * locked calls can't: aicaflow_sound_frame does the work */
SDE_ERR afx_sdSysServer(void)
{
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSysFlushHostCmd(void)
{
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSysHostCmdBufFlush(const SDE_HOST_CMD_FLUSH_MODE mode)
{
    (void)mode;
    return SDE_ERR_NOTHING;
}

void aicaflow_sound_frame(void)
{
    if (started) {
        afx_shinobi_poll();
        afx_sfx_frame();
        afx_sequences_frame();
        afx_mw_server();
    }
}

/* the SH-4 runs an interrupt's handler with the mask raised, and the main
 * loop with it at 0 */
void aicaflow_sound_wait(void)
{
    static Uint32 last;
    Uint32 now;

    if (!started || get_imask() != 0) {
        return;
    }
    now = syTmrGetCount();
    if (syTmrCountToMicro(syTmrDiffCount(last, now)) < WAIT_MICRO) {
        return;
    }
    last = now;
    aicaflow_sound_frame();
}

Sint32 aicaflow_sound_flows(const void *data, Sint32 size)
{
    if (!started || data == NULL || size <= 0) {
        return -1;
    }
    return afx_sequences_attach(data, (uint32_t)size);
}

SDE_ERR afx_sdMemBlkCreate(SDMEMBLK *handle)
{
    Sint32 i;

    for (i = 0; i < MEMORY_BLOCKS; i++) {
        if (!memory_blocks[i].used) {
            memset(&memory_blocks[i], 0, sizeof(memory_blocks[i]));
            memory_blocks[i].used = TRUE;
            *handle = (SDMEMBLK)&memory_blocks[i];
            return SDE_ERR_NOTHING;
        }
    }
    *handle = NULL;
    return SDE_ERR_HANDLE_NO_ENOUGH;
}

SDE_ERR afx_sdMemBlkDestroy(SDMEMBLK handle)
{
    if (handle == NULL) {
        return SDE_ERR_HANDLE_NULL;
    }
    ((struct memory_block *)handle)->used = FALSE;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMemBlkSetPrm(SDMEMBLK handle, const void *src_blk_ptr,
                           const Sint32 src_blk_sz,
                           const SD_MEMBLK_CALLBACK_FUNC callback_func,
                           const void *callback_first_arg)
{
    struct memory_block *block = (struct memory_block *)handle;

    (void)callback_func;
    (void)callback_first_arg;
    if (block == NULL) {
        return SDE_ERR_HANDLE_NULL;
    }
    block->data = src_blk_ptr;
    block->size = src_blk_sz;
    return SDE_ERR_NOTHING;
}

/* AICAflow's uploads take its own DMA path */
SDE_ERR afx_sdMemBlkSetTransferMode(SDE_MEMBLK_TRANSFER_MODE transfer_mode)
{
    (void)transfer_mode;
    return SDE_ERR_NOTHING;
}

/* the bank of type and number, or a free place for it, or null */
static struct bank *bank_find(SDE_DATA_TYPE type, Sint32 number)
{
    struct bank *free_bank = NULL;
    Sint32 i;

    for (i = 0; i < BANKS; i++) {
        if (banks[i].asset == AFX_ASSET_INVALID) {
            if (free_bank == NULL) {
                free_bank = &banks[i];
            }
        } else if (banks[i].type == type && banks[i].number == number) {
            return &banks[i];
        }
    }
    return free_bank;
}

/* upload size bytes at data as the bank of type and number, in place of
 * the one there was. a sequence bank stays in main memory, as do the
 * effect's banks, translated (fx_program.h): AICAflow places the effect's
 * ring itself. a program bank's effects are attached once it is in sound
 * memory */
static SDE_ERR bank_upload(SDE_DATA_TYPE type, Sint32 number, const void *data,
                           Sint32 size)
{
    struct bank *bank;
    Uint32 began;
    int result;

    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    if (type == SDE_DATA_TYPE_MIDI_SEQ_BANK) {
        return afx_sfx_sequences_attach(number, data, (uint32_t)size) == 0
                   ? SDE_ERR_NOTHING
                   : SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    if (type == SDE_DATA_TYPE_FX_PRG_WRK) {
        return SDE_ERR_NOTHING;
    }
    if (type == SDE_DATA_TYPE_FX_PRG_BANK ||
        type == SDE_DATA_TYPE_FX_OUT_BANK) {
        if (size <= 0) {
            return SDE_ERR_PRM_ILLEGAL_VALUE;
        }
        return (type == SDE_DATA_TYPE_FX_PRG_BANK
                    ? afx_fx_programs_attach(data, (uint32_t)size)
                    : afx_fx_outputs_attach(data, (uint32_t)size)) == 0
                   ? SDE_ERR_NOTHING
                   : SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    bank = bank_find(type, number);
    if (bank == NULL || data == NULL || size <= 0) {
        afx_mw_counts.upload_failures++;
        return SDE_ERR_PRM_ILLEGAL_VALUE;
    }
    if (type == SDE_DATA_TYPE_MIDI_PRG_BANK) {
        afx_sfx_programs_detach(number);
    }
    /* a bank a flow still holds goes once that flow does */
    if (bank->asset != AFX_ASSET_INVALID) {
        if (afx_asset_free(bank->asset) != 0) {
            (void)afx_asset_release(bank->asset);
        }
        bank->asset = AFX_ASSET_INVALID;
    }
    began = syTmrGetCount();
    result = afx_sample_bank_upload(data, (uint32_t)size, &bank->asset);
    if (result != 0) {
        bank->asset = AFX_ASSET_INVALID;
        afx_mw_counts.upload_failures++;
        return SDE_ERR_SND_MEM_ADR_ERR;
    }
    readout_sound_transfer(syTmrGetCount() - began, size);
    bank->type = type;
    bank->number = number;
    afx_mw_counts.uploads++;
    afx_mw_counts.upload_bytes += (Uint32)size;
    if (type == SDE_DATA_TYPE_MIDI_PRG_BANK &&
        afx_sfx_programs_attach(number, data, (uint32_t)size, bank->asset) !=
            0) {
        return SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    return SDE_ERR_NOTHING;
}

/* each bank the multi unit carries data for. where it carries none, the
 * bank keeps what it had */
SDE_ERR afx_sdMultiUnitDownload(SDMEMBLK handle)
{
    const struct memory_block *block = (const struct memory_block *)handle;
    const struct multi_unit_head *head;
    const struct multi_unit_bank *bank;
    SDE_ERR result = SDE_ERR_NOTHING;
    Sint32 i;

    if (block == NULL) {
        return SDE_ERR_HANDLE_NULL;
    }
    head = block->data;
    if (head == NULL) {
        return SDE_ERR_PTR_NULL;
    }
    if (head->type != SDE_DATA_TYPE_MULTI_UNIT) {
        return SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    if (head->ver != MULTI_UNIT_VER) {
        return SDE_ERR_DATA_ILLEGAL_VER;
    }
    bank = (const struct multi_unit_bank *)(head + 1);
    for (i = 0; i < head->num; i++, bank++) {
        if (bank->data_size > 0) {
            SDE_ERR error = bank_upload(bank->type, bank->bank,
                                        (const char *)head + bank->data_ofs,
                                        bank->data_size);

            if (result == SDE_ERR_NOTHING) {
                result = error;
            }
        }
    }
    return result;
}

SDE_ERR afx_sdBankDownload(SDMEMBLK handle, const SDE_DATA_TYPE bank_type,
                           const Sint8 bank_num)
{
    const struct memory_block *block = (const struct memory_block *)handle;

    if (block == NULL) {
        return SDE_ERR_HANDLE_NULL;
    }
    return bank_upload(bank_type, bank_num, block->data, block->size);
}

/* the port behind a handle, or null */
static struct port *port_of(SDMIDI handle)
{
    ptrdiff_t index = handle - handles;

    if (handle == NULL || index < 0 || index >= SDD_MIDI_PORT_NUM ||
        !ports[index].open) {
        return NULL;
    }
    return &ports[index];
}

SDE_ERR afx_sdMidiOpenPort(SDMIDI *handle)
{
    Sint32 i;

    for (i = 0; i < SDD_MIDI_PORT_NUM; i++) {
        if (!ports[i].open) {
            memset(&ports[i], 0, sizeof(ports[i]));
            ports[i].open = TRUE;
            *handle = &handles[i];
            return SDE_ERR_NOTHING;
        }
    }
    *handle = NULL;
    return SDE_ERR_HANDLE_NO_ENOUGH;
}

static SDE_ERR port_check(SDMIDI handle)
{
    return port_of(handle) != NULL ? SDE_ERR_NOTHING
                                   : SDE_ERR_HANDLE_ILLEGAL_VALUE;
}

/* the sequence's controls set the port's channels, and its flow plays its
 * notes, where dc.mk converted one. GetStat reports that the port plays
 * while the flow does */
SDE_ERR afx_sdMidiPlay(SDMIDI handle, const Sint8 bank_num,
                       const Sint8 data_num, const Sint8 priority)
{
    struct port *port = port_of(handle);

    (void)priority;
    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->paused = FALSE;
    afx_sequences_pause(handle - handles, 0);
    afx_sfx_sequence_start(handle - handles, bank_num, data_num);
    (void)afx_sequences_play(handle - handles, bank_num, data_num);
    return SDE_ERR_NOTHING;
}

/* the port's notes are released, and its flow stops */
SDE_ERR afx_sdMidiStop(SDMIDI handle)
{
    if (port_of(handle) == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    afx_sfx_port_stop(handle - handles);
    afx_sequences_stop(handle - handles);
    return SDE_ERR_NOTHING;
}

/* the port's flow is muted, and plays on: AICAflow can't hold a flow and
 * go on from where it stopped */
SDE_ERR afx_sdMidiPause(SDMIDI handle)
{
    struct port *port = port_of(handle);

    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->paused = TRUE;
    afx_sequences_pause(handle - handles, 1);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiContinue(SDMIDI handle)
{
    struct port *port = port_of(handle);

    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->paused = FALSE;
    afx_sequences_pause(handle - handles, 0);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiResetAllPrm(void)
{
    Sint32 i;

    for (i = 0; i < SDD_MIDI_PORT_NUM; i++) {
        ports[i].vol = 0;
        ports[i].pan = 0;
        ports[i].fx_lev = 0;
        ports[i].pitch = 0;
        afx_sfx_port_effect(i, 0);
        afx_sequences_effect(i, 0);
        afx_sequences_volume(i, 0);
        afx_sequences_pan(i, 0);
        afx_sequences_pitch(i, 0);
    }
    return SDE_ERR_NOTHING;
}

/* the port's levels, and whether its flow plays, or is paused */
SDE_ERR afx_sdMidiGetStat(SDMIDI handle, SDS_MIDI_STAT *midi_stat)
{
    const struct port *port = port_of(handle);

    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    memset(midi_stat, 0, sizeof(*midi_stat));
    midi_stat->m_Vol = port->vol;
    midi_stat->m_Pan = port->pan;
    midi_stat->m_FxLev = port->fx_lev;
    midi_stat->m_Pitch = port->pitch;
    if (afx_sequences_playing(handle - handles)) {
        midi_stat->m_Flg = SDD_PORT_FLG_PLAY;
        if (port->paused) {
            midi_stat->m_Flg |= SDD_PORT_FLG_PAUSE;
        }
    }
    return SDE_ERR_NOTHING;
}

/* pack the message as sg_sd.h says: the second data byte, the first, the
 * port and channel, and the kind */
SDE_ERR afx_sdMidiSetMes(SDMIDI handle, SDS_MIDI_MES *midi_mes_ptr,
                         const Uint8 status, ...)
{
    ptrdiff_t index = handle - handles;
    Uint8 kind = status & MES_KIND;
    int first = 0;
    int second = 0;
    va_list data;

    memset(midi_mes_ptr, 0, sizeof(*midi_mes_ptr));
    if (status >= MES_SYSTEM) {
        return SDE_ERR_NOTHING;
    }
    va_start(data, status);
    first = va_arg(data, int);
    if (kind != SDD_MIDI_MES_PRG_CHG && kind != SDD_MIDI_MES_MONO_PRES) {
        second = va_arg(data, int);
    }
    va_end(data);
    if (status < SDD_MIDI_MES_NOTE_OFF || first > 0x7f || second > 0x7f) {
        return SDE_ERR_PRM_OVER_RANGE;
    }
    midi_mes_ptr->m_Member[0] = (Uint8)second;
    midi_mes_ptr->m_Member[1] = (Uint8)first;
    midi_mes_ptr->m_Member[2] = (Uint8)((index << 4) | (status & 0x0f));
    midi_mes_ptr->m_Member[3] = (Uint8)((status >> 4) & 7);
    return SDE_ERR_NOTHING;
}

/* the message as afx_sdMidiSetMes packed it, to the port it names. a note-off
 * packs a kind of 0. so does a system message, which packs nothing else, and
 * reads as a note-off of key 0 on port 0's first channel */
SDE_ERR afx_sdMidiSendMes(SDMIDI handle, const SDS_MIDI_MES *midi_mes_ptr,
                          const Sint8 priority)
{
    const Uint8 *member = midi_mes_ptr->m_Member;

    if (port_of(handle) == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    afx_sfx_midi(
        member[2] >> 4,
        (Uint8)(SDD_MIDI_MES_NOTE_OFF | member[3] << 4 | (member[2] & 0x0f)),
        member[1], member[0], priority < 0 ? 0 : (Uint8)priority);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetVol(SDMIDI handle, const Sint8 vol, const Sint32 fade_time)
{
    struct port *port = port_of(handle);

    (void)fade_time;
    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->vol = vol;
    afx_sequences_volume(handle - handles, vol);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetPan(SDMIDI handle, const Sint8 pan, const Sint32 fade_time)
{
    struct port *port = port_of(handle);

    (void)fade_time;
    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->pan = pan;
    afx_sequences_pan(handle - handles, pan);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetPitch(SDMIDI handle, const Sint16 pitch,
                           const Sint32 fade_time)
{
    struct port *port = port_of(handle);

    (void)fade_time;
    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->pitch = pitch;
    afx_sequences_pitch(handle - handles, pitch);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetFxLev(SDMIDI handle, const Sint8 fx_lev)
{
    struct port *port = port_of(handle);

    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->fx_lev = fx_lev;
    afx_sfx_port_effect(handle - handles, fx_lev);
    afx_sequences_effect(handle - handles, fx_lev);
    return SDE_ERR_NOTHING;
}

/* the program bank's program, with the output bank's returns, as AICAflow's
 * DSP scene */
SDE_ERR afx_sdSndSetFxPrg(const Sint8 new_fx_prg_num,
                          const Sint8 new_fx_out_num)
{
    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    return afx_fx_program_set(new_fx_prg_num, new_fx_out_num) == 0
               ? SDE_ERR_NOTHING
               : SDE_ERR_PRM_ILLEGAL_VALUE;
}

SDE_ERR afx_sdSndClearFxPrg(void)
{
    if (started) {
        afx_fx_program_clear();
    }
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSndSetPanMode(const SDE_PAN_MODE pan_mode)
{
    if (pan_mode != SDE_PAN_MODE_MONO && pan_mode != SDE_PAN_MODE_STEREO) {
        return SDE_ERR_PRM_OVER_RANGE;
    }
    afx_sfx_mono(pan_mode == SDE_PAN_MODE_MONO);
    return SDE_ERR_NOTHING;
}

/* the chip's master volume stays full: each voice, stream and effect
 * return falls by vol instead, 3 dB a step below 15 */
SDE_ERR afx_sdSndSetMasterVol(const Sint8 vol)
{
    int level = vol & MASTER_MOST;

    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    afx_sfx_master(level);
    afx_sequences_master(level);
    afx_mw_master(level);
    afx_fx_program_master(level);
    return SDE_ERR_NOTHING;
}
