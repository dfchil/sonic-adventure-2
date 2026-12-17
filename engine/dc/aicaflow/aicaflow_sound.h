/* AICAflow in place of the SDK's sound library, where dc.mk's AICAFLOW
 * builds the game with AICAFLOW_SOUND.
 *
 * AICAflow owns the sound processor: the SDK's driver never starts. ADX's
 * music, voices and movie sound go out through AICAflow's streams, by the
 * middleware's sound buffer table in mw_afx.c. the game's calls of the SDK's
 * sound library go to the stand-ins in aicaflow_sound.c, by the names below,
 * in each file that includes this header after sg_sd.h: the stand-ins start
 * AICAflow, upload the game's sound banks to sound memory through it, and
 * play the game's effects from the MIDI messages its ports are sent
 * (sfx.h) */
#ifndef AICAFLOW_SOUND_H
#define AICAFLOW_SOUND_H

#include <sg_sd.h>
#include <sg_xpt.h>

struct mw_sblib_vtbl;

/* what the replacement has counted, for the readout's sound page */
struct afx_mw_counts {
    Uint32 init_ms; /* how long AICAflow took to start */
    Uint32 refused; /* stream calls that failed */
    Sint32 last_error; /* most recent stream startup error */
    Uint32 skips; /* writes not where the renderer's last one ended */
    /* times a stream went on from the renderer's write, past what it had
     * played, after the renderer ran dry */
    Uint32 gaps;
    Uint32 underruns; /* times a stream played past its data */
    Uint32 requested;
    Uint32 attached;
    Uint32 failed;
    Uint32 bad_files;
    Uint32 uploads; /* banks uploaded to sound memory */
    Uint32 upload_failures; /* banks that found no room or failed */
};
extern struct afx_mw_counts afx_mw_counts;

/* the middleware's sound buffers over AICAflow's streams, which mw_rna.c's
 * mwRnaInit takes in place of mw_sdsb.c's */
struct mw_sblib_vtbl *afx_mw_sound_library(void);
/* the master volume, level 0 to 15: each step below 15 takes the streams
 * 3 dB lower, from afx_mw_server's next pass, and 0 silences them */
void afx_mw_master(int level);
/* the sound buffers' part of aicaflow_sound_frame */
void afx_mw_server(void);
void afx_mw_drain(void);
/* the main loop's part, once a frame, outside any interrupt: AICAflow's
 * reports, and the streams' starts, stops, levels and staged data */
void aicaflow_sound_frame(void);
void afx_movie_blank(void);
void afx_movie_drain(void);
/* mark the frame's aicaflow_sound_frame due, as frame_wait starts, after the
 * game's sound calls for the frame */
void aicaflow_sound_due(void);
/* the frame's aicaflow_sound_frame, where it is due: from a wait of
 * Kamui's with room before the next blank (src/sound/adx.c), or after the
 * flip where none had room */
void aicaflow_sound_idle(void);
/* aicaflow_sound_frame's work while a disc read blocks the main loop, at
 * most once a millisecond, and only outside an interrupt handler */
void aicaflow_sound_wait(void);
/* upload the flows of a sound file's sequences, from the flow file of size
 * bytes at data that dc.mk converts beside it (sequences.h), once the file's
 * banks are downloaded */
int aicaflow_sound_flows(const void *data, Sint32 size);

SDE_ERR afx_sdLibInit(void *wrk_ptr, Sint32 mem_blk_handle_max,
                      Sint32 reserved);
SDE_ERR afx_sdDrvInit(SDMEMBLK handle);
SDE_ERR afx_sdSysSetSlotMax(Sint32 midi_slot_max, Sint32 shot_slot_max,
                            Sint32 pstm_slot_max);
SDE_ERR afx_sdSysFinish(void);
SDE_ERR afx_sdSysFlushHostCmd(void);
SDE_ERR afx_sdSysHostCmdBufFlush(const SDE_HOST_CMD_FLUSH_MODE mode);
SDE_ERR afx_sdMemBlkCreate(SDMEMBLK *handle);
SDE_ERR afx_sdMemBlkDestroy(SDMEMBLK handle);
SDE_ERR afx_sdMemBlkSetPrm(SDMEMBLK handle, const void *src_blk_ptr,
                           const Sint32 src_blk_sz,
                           const SD_MEMBLK_CALLBACK_FUNC callback_func,
                           const void *callback_first_arg);
SDE_ERR afx_sdMultiUnitDownload(SDMEMBLK handle);
SDE_ERR afx_sdBankDownload(SDMEMBLK handle, const SDE_DATA_TYPE bank_type,
                           const Sint8 bank_num);
SDE_ERR afx_sdMidiOpenPort(SDMIDI *handle);
SDE_ERR afx_sdMidiPlay(SDMIDI handle, const Sint8 bank_num,
                       const Sint8 data_num, const Sint8 priority);
SDE_ERR afx_sdMidiStop(SDMIDI handle);
SDE_ERR afx_sdMidiPause(SDMIDI handle);
SDE_ERR afx_sdMidiContinue(SDMIDI handle);
SDE_ERR afx_sdMidiResetAllPrm(void);
SDE_ERR afx_sdMidiGetStat(SDMIDI handle, SDS_MIDI_STAT *midi_stat);
SDE_ERR afx_sdMidiSetMes(SDMIDI handle, SDS_MIDI_MES *midi_mes_ptr, int status,
                         ...);
SDE_ERR afx_sdMidiSendMes(SDMIDI handle, const SDS_MIDI_MES *midi_mes_ptr,
                          const Sint8 priority);
SDE_ERR afx_sdMidiSetVol(SDMIDI handle, const Sint8 vol,
                         const Sint32 fade_time);
SDE_ERR afx_sdMidiSetPan(SDMIDI handle, const Sint8 pan,
                         const Sint32 fade_time);
SDE_ERR afx_sdMidiSetPitch(SDMIDI handle, const Sint16 pitch,
                           const Sint32 fade_time);
SDE_ERR afx_sdMidiSetFxLev(SDMIDI handle, const Sint8 fx_lev);
SDE_ERR afx_sdSndSetFxPrg(const Sint8 new_fx_prg_num,
                          const Sint8 new_fx_out_num);
SDE_ERR afx_sdSndClearFxPrg(void);
SDE_ERR afx_sdSndSetPanMode(const SDE_PAN_MODE pan_mode);
SDE_ERR afx_sdSndSetMasterVol(const Sint8 vol);

#define sdLibInit afx_sdLibInit
#define sdDrvInit afx_sdDrvInit
#define sdSysSetSlotMax afx_sdSysSetSlotMax
#define sdSysFinish afx_sdSysFinish
#define sdSysFlushHostCmd afx_sdSysFlushHostCmd
#define sdSysHostCmdBufFlush afx_sdSysHostCmdBufFlush
#define sdMemBlkCreate afx_sdMemBlkCreate
#define sdMemBlkDestroy afx_sdMemBlkDestroy
#define sdMemBlkSetPrm afx_sdMemBlkSetPrm
#define sdMultiUnitDownload afx_sdMultiUnitDownload
#define sdBankDownload afx_sdBankDownload
#define sdMidiOpenPort afx_sdMidiOpenPort
#define sdMidiPlay afx_sdMidiPlay
#define sdMidiStop afx_sdMidiStop
#define sdMidiPause afx_sdMidiPause
#define sdMidiContinue afx_sdMidiContinue
#define sdMidiResetAllPrm afx_sdMidiResetAllPrm
#define sdMidiGetStat afx_sdMidiGetStat
#define sdMidiSetMes afx_sdMidiSetMes
#define sdMidiSendMes afx_sdMidiSendMes
#define sdMidiSetVol afx_sdMidiSetVol
#define sdMidiSetPan afx_sdMidiSetPan
#define sdMidiSetPitch afx_sdMidiSetPitch
#define sdMidiSetFxLev afx_sdMidiSetFxLev
#define sdSndSetFxPrg afx_sdSndSetFxPrg
#define sdSndClearFxPrg afx_sdSndClearFxPrg
#define sdSndSetPanMode afx_sdSndSetPanMode
#define sdSndSetMasterVol afx_sdSndSetMasterVol

#endif
