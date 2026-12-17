/* the stand-ins for the SDK's sound library that aicaflow_sound.h names. a
 * bank download uploads the bank to sound memory through AICAflow's
 * synchronous DMA, as the SDK did, though with interrupts open. the ports'
 * MIDI plays by sfx.c, their sequences by sequences.h, and the effect by
 * fx_program.h. the remaining calls do nothing */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/aicaflow_sound.h>
#include <engine/dc/aicaflow/fx_program.h>
#include <engine/dc/aicaflow/sequences.h>
#include <engine/dc/aicaflow/sfx.h>

#include <aicaflow/host.h>
#include <aicaflow/codec.h>
#include <machine.h>
#include <platform_shim.h>

#include <sg_sd.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* clang-format, which doesn't know #embed, would split its file name */
/* clang-format off */
static const uint8_t firmware[] = {
#embed <aicaflow.drv>
};
/* clang-format on */

/* how often aicaflow_sound_wait does the frame's work, in microseconds */
#define WAIT_MICRO 1000
/* how long an upload waits for AICAflow to free the bank it replaces */
#define FREE_WAIT_MICRO 100000
/* the banks sound memory holds at once */
#define BANKS 64
/* the multi unit's version, as sd_multi_unit_download.c takes it */
#define MULTI_UNIT_VER 2
/* the master volume's most, which the sound library's command carries in
 * four bits */
#define MASTER_MOST 15
/* the kind of a MIDI message's status */
#define MES_KIND 0xf0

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

/* the one memory block the game sets up at a time */
struct memory_block {
    const void *data;
    Sint32 size;
};

/* a bank in sound memory: its type and number, and AICAflow's asset */
struct bank {
    SDE_DATA_TYPE type;
    Sint32 number;
    afx_asset_t asset;
};

static Bool started;
static struct memory_block memory_block;
static struct bank banks[BANKS];
/* the ports' handles, and how many the game has opened */
static SDHANDLE handles[SDD_MIDI_PORT_NUM];
static Sint32 ports_open;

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
    afx_mw_counts.init_ms = (Uint32)afx_host_timer_ms_gettime64() - began;
    if (result != 0) {
        return SDE_ERR_DRV_PROBLEM;
    }
    started = TRUE;
    ports_open = 0;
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
    /* Notes and converted sequences share the MIDI pool. Leave the other
     * channels to the game's three stereo streams. */
    (void)shot_slot_max;
    (void)pstm_slot_max;
    afx_sfx_limit((uint32_t)midi_slot_max);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSysFinish(void)
{
    if (started) {
        afx_mw_drain();
        afx_sfx_shutdown();
        afx_shutdown();
        memset(banks, 0, sizeof(banks));
        ports_open = 0;
        afx_shinobi_exit();
        started = FALSE;
    }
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

/* TRUE from frame_wait's start until the frame's aicaflow_sound_frame */
static Bool due;

void aicaflow_sound_due(void)
{
    due = TRUE;
}

void aicaflow_sound_idle(void)
{
    if (due) {
        due = FALSE;
        aicaflow_sound_frame();
    }
}

void aicaflow_sound_frame(void)
{
    if (started) {
        afx_shinobi_poll();
        afx_fx_program_retry();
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

int aicaflow_sound_flows(const void *data, Sint32 size)
{
    int attached =
        started && size > 0 ? afx_sequences_attach(data, (uint32_t)size) : -1;
    if (attached < 0) {
        afx_mw_counts.bad_files++;
    } else {
        Uint32 requested = afx_read32((const uint8_t *)data + 4);
        afx_mw_counts.requested += requested;
        afx_mw_counts.attached += attached;
        afx_mw_counts.failed += requested - attached;
    }
    return attached;
}

SDE_ERR afx_sdMemBlkCreate(SDMEMBLK *handle)
{
    memset(&memory_block, 0, sizeof(memory_block));
    *handle = (SDMEMBLK)&memory_block;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMemBlkDestroy(SDMEMBLK handle)
{
    return handle != NULL ? SDE_ERR_NOTHING : SDE_ERR_HANDLE_NULL;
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
    /* the flows that held the bank go as AICAflow recycles their instances,
     * a voice's that stopped earlier too: wait for that, so that the upload
     * finds the bank's memory free. one still held goes once its flows do */
    if (bank->asset != AFX_ASSET_INVALID) {
        Uint32 began = syTmrGetCount();

        while (afx_asset_free(bank->asset) != 0) {
            if (syTmrCountToMicro(syTmrDiffCount(began, syTmrGetCount())) >=
                FREE_WAIT_MICRO) {
                (void)afx_asset_release(bank->asset);
                break;
            }
            afx_shinobi_poll();
        }
        bank->asset = AFX_ASSET_INVALID;
    }
    result = afx_sample_bank_upload(data, (uint32_t)size, &bank->asset);
    if (result != 0) {
        bank->asset = AFX_ASSET_INVALID;
        afx_mw_counts.upload_failures++;
        return SDE_ERR_SND_MEM_ADR_ERR;
    }
    /* a program bank whose programs don't attach would hold sound memory
     * that nothing can play: drop it, as a failed upload leaves none */
    if (type == SDE_DATA_TYPE_MIDI_PRG_BANK &&
        afx_sfx_programs_attach(number, data, (uint32_t)size, bank->asset) !=
            0) {
        (void)afx_asset_release(bank->asset);
        bank->asset = AFX_ASSET_INVALID;
        afx_mw_counts.upload_failures++;
        return SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    bank->type = type;
    bank->number = number;
    afx_mw_counts.uploads++;
    return SDE_ERR_NOTHING;
}

/* each bank the multi unit carries data for. where it carries none, the
 * bank keeps what it had */
SDE_ERR afx_sdMultiUnitDownload(SDMEMBLK handle)
{
    const struct memory_block *block = (const struct memory_block *)handle;
    const struct multi_unit_head *head;
    const struct multi_unit_bank *bank;
    Sint32 i;

    if (block == NULL) {
        return SDE_ERR_HANDLE_NULL;
    }
    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    head = block->data;
    if (head == NULL) {
        return SDE_ERR_PTR_NULL;
    }
    /* A direct SDK download may supply zero for an unknown length. */
    if (block->size < 0 ||
        (block->size && (size_t)block->size < sizeof(*head))) {
        return SDE_ERR_PRM_ILLEGAL_VALUE;
    }
    if (head->type != SDE_DATA_TYPE_MULTI_UNIT) {
        return SDE_ERR_DATA_ILLEGAL_TYPE;
    }
    if (head->ver != MULTI_UNIT_VER) {
        return SDE_ERR_DATA_ILLEGAL_VER;
    }
    if (head->num < 0 ||
        (block->size &&
         (size_t)head->num >
             ((size_t)block->size - sizeof(*head)) / sizeof(*bank))) {
        return SDE_ERR_PRM_ILLEGAL_VALUE;
    }
    bank = (const struct multi_unit_bank *)(head + 1);
    for (i = 0; i < head->num; i++) {
        Sint32 offset = bank[i].data_ofs;
        Sint32 size = bank[i].data_size;
        /* The SDK keeps the old bank on a nonpositive size. The JP disc
         * commonly stores -1 for both the offset and the size. */
        if (size <= 0) {
            continue;
        }
        if (offset < 0 || (block->size && (offset > block->size ||
                                           size > block->size - offset))) {
            return SDE_ERR_PRM_ILLEGAL_VALUE;
        }
    }
    for (i = 0; i < head->num; i++, bank++) {
        if (bank->data_size > 0) {
            SDE_ERR error = bank_upload(bank->type, bank->bank,
                                        (const char *)head + bank->data_ofs,
                                        bank->data_size);

            if (error != SDE_ERR_NOTHING) {
                return error;
            }
        }
    }
    return SDE_ERR_NOTHING;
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

static SDE_ERR port_error(SDMIDI handle)
{
    return !started         ? SDE_ERR_NO_INIT
           : handle == NULL ? SDE_ERR_HANDLE_NULL
                            : SDE_ERR_HANDLE_ILLEGAL_VALUE;
}

/* the number of the open port behind a handle, or -1 */
static int port_of(SDMIDI handle)
{
    int i;
    for (i = 0; i < ports_open; i++) {
        if (handle == &handles[i]) {
            return i;
        }
    }
    return -1;
}

SDE_ERR afx_sdMidiOpenPort(SDMIDI *handle)
{
    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    if (!handle) {
        return SDE_ERR_NOTHING;
    }
    if (ports_open == SDD_MIDI_PORT_NUM) {
        *handle = NULL;
        return SDE_ERR_HANDLE_NO_ENOUGH;
    }
    *handle = &handles[ports_open++];
    return SDE_ERR_NOTHING;
}

/* the sequence's controls set the port's channels, and its flow plays its
 * notes, where dc.mk converted one */
SDE_ERR afx_sdMidiPlay(SDMIDI handle, const Sint8 bank_num,
                       const Sint8 data_num, const Sint8 priority)
{
    int port = port_of(handle);

    (void)priority;
    if (port < 0) {
        return port_error(handle);
    }
    afx_sfx_sequence_start(port, bank_num, data_num);
    (void)afx_sequences_play(port, bank_num, data_num);
    return SDE_ERR_NOTHING;
}

/* the port's notes are released, and its flow stops */
SDE_ERR afx_sdMidiStop(SDMIDI handle)
{
    int port = port_of(handle);

    if (port < 0) {
        return port_error(handle);
    }
    afx_sfx_port_stop(port);
    afx_sequences_stop(port);
    return SDE_ERR_NOTHING;
}

/* the port's flow pauses, and its notes go (sequences.h) */
SDE_ERR afx_sdMidiPause(SDMIDI handle)
{
    int port = port_of(handle);

    if (port < 0) {
        return port_error(handle);
    }
    afx_sequences_pause(port, 1);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiContinue(SDMIDI handle)
{
    int port = port_of(handle);

    if (port < 0) {
        return port_error(handle);
    }
    afx_sequences_pause(port, 0);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiResetAllPrm(void)
{
    int i;
    if (!started) {
        return SDE_ERR_NO_INIT;
    }

    for (i = 0; i < SDD_MIDI_PORT_NUM; i++) {
        afx_sfx_port_effect(i, 0);
        afx_sequences_effect(i, 0);
        afx_sequences_volume(i, 0);
        afx_sequences_pan(i, 0);
        afx_sequences_pitch(i, 0);
    }
    return SDE_ERR_NOTHING;
}

/* whether the port's flow plays, or is paused: the flags are all the game
 * reads */
SDE_ERR afx_sdMidiGetStat(SDMIDI handle, SDS_MIDI_STAT *midi_stat)
{
    int port = port_of(handle);

    if (port < 0) {
        return port_error(handle);
    }
    if (!midi_stat) {
        return SDE_ERR_PTR_NULL;
    }
    memset(midi_stat, 0, sizeof(*midi_stat));
    if (afx_sequences_playing(port)) {
        midi_stat->m_Flg = SDD_PORT_FLG_PLAY;
        if (afx_sequences_paused(port)) {
            midi_stat->m_Flg |= SDD_PORT_FLG_PAUSE;
        }
    }
    return SDE_ERR_NOTHING;
}

/* pack the message as sg_sd.h says: the second data byte, the first, the
 * port and channel, and the kind. Use the promoted type before varargs. */
SDE_ERR afx_sdMidiSetMes(SDMIDI handle, SDS_MIDI_MES *midi_mes_ptr, int status,
                         ...)
{
    int index = port_of(handle);
    int first;
    int second = 0;
    va_list data;

    if (index < 0) {
        return port_error(handle);
    }
    if (!midi_mes_ptr) {
        return SDE_ERR_PTR_NULL;
    }
    memset(midi_mes_ptr, 0, sizeof(*midi_mes_ptr));
    if (status >= MES_KIND) {
        return SDE_ERR_NOTHING;
    }
    if (status < SDD_MIDI_MES_NOTE_OFF) {
        return SDE_ERR_PRM_OVER_RANGE;
    }
    va_start(data, status);
    first = va_arg(data, int);
    if ((status & MES_KIND) != SDD_MIDI_MES_PRG_CHG &&
        (status & MES_KIND) != SDD_MIDI_MES_MONO_PRES) {
        second = va_arg(data, int);
    }
    va_end(data);
    if ((unsigned)first > 0x7f || (unsigned)second > 0x7f) {
        return SDE_ERR_PRM_OVER_RANGE;
    }
    midi_mes_ptr->m_Member[0] = (Uint8)second;
    midi_mes_ptr->m_Member[1] = (Uint8)first;
    midi_mes_ptr->m_Member[2] = (Uint8)((index << 4) | (status & 0x0f));
    midi_mes_ptr->m_Member[3] = (Uint8)((status >> 4) & 7);
    return SDE_ERR_NOTHING;
}

/* the message as afx_sdMidiSetMes packed it, to the port it names: a
 * note-off packs a kind of 0 */
SDE_ERR afx_sdMidiSendMes(SDMIDI handle, const SDS_MIDI_MES *midi_mes_ptr,
                          const Sint8 priority)
{
    const Uint8 *member;

    if (port_of(handle) < 0) {
        return port_error(handle);
    }
    if (!midi_mes_ptr) {
        return SDE_ERR_PTR_NULL;
    }
    member = midi_mes_ptr->m_Member;
    afx_sfx_midi(
        member[2] >> 4,
        (Uint8)(SDD_MIDI_MES_NOTE_OFF | member[3] << 4 | (member[2] & 0x0f)),
        member[1], member[0], priority < 0 ? 0 : (Uint8)priority);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetVol(SDMIDI handle, const Sint8 vol, const Sint32 fade_time)
{
    int port = port_of(handle);

    (void)fade_time;
    if (port < 0) {
        return port_error(handle);
    }
    afx_sequences_volume(port, vol);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetPan(SDMIDI handle, const Sint8 pan, const Sint32 fade_time)
{
    int port = port_of(handle);

    (void)fade_time;
    if (port < 0) {
        return port_error(handle);
    }
    afx_sequences_pan(port, pan);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetPitch(SDMIDI handle, const Sint16 pitch,
                           const Sint32 fade_time)
{
    int port = port_of(handle);

    (void)fade_time;
    if (port < 0) {
        return port_error(handle);
    }
    afx_sequences_pitch(port, pitch);
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetFxLev(SDMIDI handle, const Sint8 fx_lev)
{
    int port = port_of(handle);

    if (port < 0) {
        return port_error(handle);
    }
    afx_sfx_port_effect(port, fx_lev);
    afx_sequences_effect(port, fx_lev);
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

/* The DSP receives the attenuated voices. Leave its returns and delay
 * ring alone when the master changes. */
SDE_ERR afx_sdSndSetMasterVol(const Sint8 vol)
{
    int level = vol & MASTER_MOST;

    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    afx_sfx_master(level);
    afx_sequences_master(level);
    afx_mw_master(level);
    return SDE_ERR_NOTHING;
}
