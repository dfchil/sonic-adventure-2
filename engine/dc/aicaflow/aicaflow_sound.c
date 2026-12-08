/* the stand-ins for the SDK's sound library that aicaflow_sound.h names,
 * where dc.mk's AICAFLOW builds the game with AICAFLOW_SOUND.
 *
 * sdLibInit's stand-in starts AICAflow with its firmware in place of the
 * SDK's driver, which the game still reads but nothing starts. a download of
 * the game's sound banks, one at a time or by a multi unit, uploads each
 * bank's bytes to sound memory through AICAflow's synchronous DMA, as SDK's
 * did, though with interrupts open: the readout's sound page shows how long
 * each took. the MIDI ports keep their levels and report that nothing
 * plays: no effect plays yet. the remaining calls do nothing */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/aicaflow_sound.h>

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
 * the one there was */
static SDE_ERR bank_upload(SDE_DATA_TYPE type, Sint32 number, const void *data,
                           Sint32 size)
{
    struct bank *bank = bank_find(type, number);
    Uint32 began;
    int result;

    if (!started) {
        return SDE_ERR_NO_INIT;
    }
    if (bank == NULL || data == NULL || size <= 0) {
        afx_mw_counts.upload_failures++;
        return SDE_ERR_PRM_ILLEGAL_VALUE;
    }
    if (bank->asset != AFX_ASSET_INVALID) {
        afx_asset_free(bank->asset);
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

SDE_ERR afx_sdMidiPlay(SDMIDI handle, const Sint8 bank_num,
                       const Sint8 data_num, const Sint8 priority)
{
    (void)bank_num;
    (void)data_num;
    (void)priority;
    return port_check(handle);
}

SDE_ERR afx_sdMidiStop(SDMIDI handle)
{
    return port_check(handle);
}

SDE_ERR afx_sdMidiPause(SDMIDI handle)
{
    return port_check(handle);
}

SDE_ERR afx_sdMidiContinue(SDMIDI handle)
{
    return port_check(handle);
}

SDE_ERR afx_sdMidiResetAllPrm(void)
{
    Sint32 i;

    for (i = 0; i < SDD_MIDI_PORT_NUM; i++) {
        ports[i].vol = 0;
        ports[i].pan = 0;
        ports[i].fx_lev = 0;
        ports[i].pitch = 0;
    }
    return SDE_ERR_NOTHING;
}

/* the port's levels, and flags that say nothing plays */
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

SDE_ERR afx_sdMidiSendMes(SDMIDI handle, const SDS_MIDI_MES *midi_mes_ptr,
                          const Sint8 priority)
{
    (void)midi_mes_ptr;
    (void)priority;
    return port_check(handle);
}

SDE_ERR afx_sdMidiSetVol(SDMIDI handle, const Sint8 vol, const Sint32 fade_time)
{
    struct port *port = port_of(handle);

    (void)fade_time;
    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->vol = vol;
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
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdMidiSetFxLev(SDMIDI handle, const Sint8 fx_lev)
{
    struct port *port = port_of(handle);

    if (port == NULL) {
        return SDE_ERR_HANDLE_ILLEGAL_VALUE;
    }
    port->fx_lev = fx_lev;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSndSetFxPrg(const Sint8 new_fx_prg_num,
                          const Sint8 new_fx_out_num)
{
    (void)new_fx_prg_num;
    (void)new_fx_out_num;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSndClearFxPrg(void)
{
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSndSetPanMode(const SDE_PAN_MODE pan_mode)
{
    (void)pan_mode;
    return SDE_ERR_NOTHING;
}

SDE_ERR afx_sdSndSetMasterVol(const Sint8 vol)
{
    (void)vol;
    return SDE_ERR_NOTHING;
}
