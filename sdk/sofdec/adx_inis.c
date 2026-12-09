/* CRI ADX's start and end, its V-blank server, and its streams' records */
#include <adx_crs.h>
#include <adxahx.h>
#include <adx_errs.h>
#include <adx_inis.h>
#include <adx_rnas.h>
#include <adx_sjd.h>
#include <adx_stmc.h>
#include <cri_adxf.h>
#include <cri_adxt.h>
#include <cri_lsc.h>
#include <sg_chain.h>
#include <mw_rna.h>
#include <sg_xpt.h>
#include <sj.h>
#include <string.h>
#ifdef NONMATCHING
/* syTmrGetCount, which times the blanks for ADXT_ExecIdleServer */
#include <shinobi.h>
#endif

/* ADXT_VsyncProc's priority on the V-blank chain, which calls lower
 * priorities first */
#define VSYNC_PRIORITY 112

/* the member exports these names, though no header of the SDK declares
 * them */
/* NOLINTBEGIN(misc-use-internal-linkage) */
void ADXT_ConfigVsyncSvr(Bool flag);
void adxini_rnaerr_cbfn(void *obj, char *msg);

/* the text "MARK:adxt_obj", which nothing in ADX reads */
char adxt_obj_mark[] = "MARK:adxt_obj";
ADX_TALK adxt_obj[ADXT_MAX_OBJ] = {0};
/* the handler number syChainAddHandler gave ADXT_VsyncProc on the V-blank
 * chain, or 0 while it has none */
SYCHAIN adxt_chain = 0;
/* the ADXT_Init calls that no ADXT_Finish has matched yet */
Sint32 adxt_init_cnt = 0;
/* the outermost ADXT_Init adds ADXT_VsyncProc to the V-blank chain only
 * while this is TRUE */
Bool adxt_vsync_svr_flag = TRUE;
Sint32 adxt_vsync_cnt = 0;
/* NOLINTEND(misc-use-internal-linkage) */

void ADXT_ConfigVsyncSvr(Bool flag)
{
    adxt_vsync_svr_flag = flag;
}

/* the sound output's error function, which reports msg as the library's
 * error */
void adxini_rnaerr_cbfn(void *obj, char *msg)
{
    ADXERR_CallErrFunc1(msg);
}

#ifdef NONMATCHING
/* the port's: a wait of the main loop's, such as Kamui's for the flip
 * (src/sound/adx.c), can run ADX's server ahead of the blank, in time the
 * frame would spend waiting, where the blank's interrupt would take it from
 * the next frame. adxt_covered is the blank whose pass has run: an idle pass
 * covers the blank after the count it finds, and the interrupt runs one only
 * for a blank no idle pass covered, so a blank gets one pass either way.
 * adxt_idle is TRUE while the main loop runs one, which the interrupt then
 * leaves alone. adxt_blank_at is the timer's count at the last blank, and
 * adxt_blank_period the counts from the blank before */
static volatile Sint32 adxt_covered;
static volatile Bool adxt_idle;
static volatile Uint32 adxt_blank_at;
static volatile Uint32 adxt_blank_period;
/* the passes run in the main loop's waits, and in the blank's interrupt,
 * for the readout's sound page */
/* NOLINTBEGIN(misc-use-internal-linkage) */
Uint32 adxt_idle_passes;
Uint32 adxt_blank_passes;
/* NOLINTEND(misc-use-internal-linkage) */
/* the microseconds an idle pass needs left before the next blank: a pass
 * runs some 0.2 ms, and up to 4.5 ms seen. a pass that runs past the blank
 * holds the frame's flip to the blank after, so a wait with less left leaves
 * the pass to the blank's interrupt */
#define IDLE_ROOM_MICRO 5000

/* adxt_vsync_cnt, which the blank's interrupt counts, read as the
 * interrupt left it: a wait of the main loop's calls ADXT_ExecIdleServer
 * over and over, and LTO could keep the count it read before */
#define BLANKS (*(volatile Sint32 *)&adxt_vsync_cnt)

void ADXT_ExecIdleServer(void)
{
    Sint32 blank = BLANKS;
    Uint32 period = adxt_blank_period;
    Uint32 spent;
    Uint32 room;

    if (adxt_chain == 0 || adxt_covered > blank) {
        return;
    }
    spent = syTmrDiffCount(adxt_blank_at, syTmrGetCount());
    if (period <= spent) {
        return;
    }
    room = syTmrCountToMicro(period - spent);
    if (room < IDLE_ROOM_MICRO) {
        return;
    }
    adxt_idle = TRUE;
    /* a blank between the read of the count and here ran its own pass, and
     * this one covers the blank after that */
    adxt_covered = BLANKS + 1;
    ADXT_ExecServer();
    adxt_idle_passes++;
    adxt_idle = FALSE;
}
#endif

void ADXT_VsyncProc(void)
{
#ifdef NONMATCHING
    /* this side times the blanks, so that ADXT_ExecIdleServer knows how
     * long the frame has left */
    Uint32 now = syTmrGetCount();

    adxt_blank_period = syTmrDiffCount(adxt_blank_at, now);
    adxt_blank_at = now;
#endif
    adxt_vsync_cnt++;
#ifdef NONMATCHING
    /* this side leaves the pass out where an idle one covered this blank, or
     * one is running in the main loop now */
    if (adxt_idle || adxt_covered >= adxt_vsync_cnt) {
        return;
    }
    adxt_covered = adxt_vsync_cnt;
#endif
    ADXT_ExecServer();
#ifdef NONMATCHING
    /* this side counts the pass for the readout's sound page */
    adxt_blank_passes++;
#endif
}

void ADXT_Init(void)
{
    if (adxt_init_cnt == 0) {
        ADXCRS_Init();
        ADXCRS_Lock();
        SJUNI_Init();
        SJRBF_Init();
        SJMEM_Init();
        ADXERR_Init();
        ADXSTM_Init();
        ADXSJD_Init();
        ADXF_Init();
        ADXRNA_Init();
        adxahx_init();
        mwRnaEntryErrFunc(adxini_rnaerr_cbfn, NULL);
        memset(adxt_obj, 0, sizeof(adxt_obj));
        LSC_Init();
        if (adxt_vsync_svr_flag == TRUE) {
            /* the chain calls each handler with its arg, null here, which
             * ADXT_VsyncProc doesn't take. the argument arrives in a
             * register that ADXT_VsyncProc never reads */
            adxt_chain = syChainAddHandler(SYD_CHAIN_EVENT_IML6_VBLANK,
                                           (void (*)(void *))ADXT_VsyncProc,
                                           VSYNC_PRIORITY, NULL);
        }
        adxt_vsync_cnt = 0;
#ifdef NONMATCHING
        /* the count starts again, and so does the blank the last pass
         * covered: one left from before would hold the interrupt's passes
         * off until the new count reached it */
        adxt_covered = 0;
#endif
        ADXCRS_Unlock();
    }
    adxt_init_cnt++;
}

void ADXT_ResetLibrary(void)
{
    adxt_init_cnt = 0;
    ADXT_Init();
}

void ADXT_Finish(void)
{
    adxt_init_cnt--;
    if (adxt_init_cnt != 0) {
        return;
    }
    ADXCRS_Lock();
    if (adxt_chain != 0) {
        syChainDeleteHandler(adxt_chain);
        adxt_chain = 0;
    }
    LSC_Finish();
    ADXCRS_Unlock();
    ADXRNA_Finish();
    ADXCRS_Lock();
    ADXF_Finish();
    ADXSJD_Finish();
    ADXSTM_Finish();
    ADXERR_Finish();
    SJMEM_Finish();
    SJRBF_Finish();
    SJUNI_Finish();
    ADXCRS_Unlock();
}
