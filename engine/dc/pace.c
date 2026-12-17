/* the port's end of each frame, and the split frame its 60 fps shows. port.h
 * gives the split's rule. make dc links this into 1ST_READ.BIN after the
 * image's sources */
#include <kamui_buffer.h>
#include <ninja.h>
#include <nj_global.h>
#include <rnext.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <string.h>
#ifdef DREAMCAST
#include <sh4zam/shz_xmtrx.h>
#endif

#include "engine/dc/port.h"
#include "system/frame.h"
#ifdef PORT_PICTURES
#include "engine/dc/pictures.h"
#define PLAN(reason) picture_result((reason), late)
#else
#define PLAN(reason) ((void)0)
#endif

/* syTmrGetCount's counts in a vertical blank, at 1.28 microseconds a count:
 * at 59.94 blanks a second, and at DISPLAY_PAL's 50. every display but
 * DISPLAY_PAL takes the shorter blank, which lets no frame fit that
 * doesn't */
#define BLANK_COUNTS 13034
#define PAL_BLANK_COUNTS 15625
/* the counts a frame must spare to count toward engaging the split: a
 * fourteenth of blank, a blank's counts. a smaller room would let the split
 * engage and end by turns */
#define ENGAGE_ROOM(blank) ((blank) / 14)
/* the counts the PVR's last TA and last render must each spare in a blank to
 * count a frame toward engaging the split: a tenth of a blank, since the
 * next can run longer. a split frame starts a TA and a render at each blank,
 * and Kamui flips only at a blank where neither runs */
#define RENDER_ROOM(blank) ((blank) / 10)

/* the frame running. start is when its first step began. asked is TRUE once
 * a loop offered it to the split, refused once a loop refused it at any
 * step, and count the steps it takes. first is how long its first step ran,
 * and steps how long all of them did. shown is TRUE where the split's
 * picture showed. a frame that shows it holds that picture's time in the
 * times after it, which nothing reads while the split is engaged */
static struct {
    Uint32 start;
    int asked;
    int refused;
    int count;
    Uint32 first;
    Uint32 steps;
    int shown;
} frame;
/* TRUE while frames split. fit_run counts the held frames in a row that fit.
 * late_at holds the split frame counts of the last LATE_LIMIT - 1 split frames
 * that ran late, 0 where none has, and late_slot the oldest of them */
static int engaged;
static int fit_run;
static int late_at[LATE_LIMIT - 1];
static int late_slot;
/* the frames the split stays off for yet, those it stays off for when it
 * next ends, and the frames it has lasted */
static int wait_left;
static int wait_next = SETTLE_FRAMES;
static int lasted;
int present_first;

/* what a camera's draw leaves in Ninja that a step may read: the screen, the
 * clips, the matrix stack's top, its depth and its base, the view matrix,
 * and the matrix loaded in XMTRX. a push and a pop move the top and the
 * depth together, so both go back. a matrix between the base and the top
 * stays as the picture's draws leave it, since a step pops only what it
 * pushed: no step pops a matrix left by an earlier step (shipped thunder_step
 * leaked a bolt's matrix when the bolt passed its length, which the port pops
 * on return). each matrix stands alone, since make dc's NJS_MATRIX aligns to
 * 8 and a structure's members to 4 */
static struct {
    NJS_SCREEN screen;
    NJS_POINT2 clip[2];
    Float near_clip;
    Float far_clip;
    NJS_MATRIX *top;
    Sint32 depth;
} kept;
static NJS_MATRIX kept_top;
static NJS_MATRIX kept_base;
static NJS_MATRIX kept_view;
#ifdef DREAMCAST
static NJS_MATRIX kept_loaded;
#endif

static void view_get(void)
{
    kept.screen = _nj_screen_;
    kept.clip[0] = _nj_2d_clip_[0];
    kept.clip[1] = _nj_2d_clip_[1];
    kept.near_clip = _nj_near_clip_;
    kept.far_clip = _nj_far_clip_;
    kept.top = _nj_current_matrix_ptr_;
    kept.depth = _nj_stack_size_;
#ifdef DREAMCAST
    /* faster: SH4ZAM's copies and its store of XMTRX move pairs of floats,
     * and each matrix here lies on 8: the stack's slots, since njInitMatrix
     * takes it on 32, and the view and the kept matrices, since make dc's
     * NJS_MATRIX aligns to 8 */
    zam_copy_matrix(&kept_top, kept.top);
    zam_copy_matrix(&kept_base, _nj_base_matrix_ptr_);
    zam_copy_matrix(&kept_view, &_nj_view_matrix_);
    shz_xmtrx_store_4x4((shz_mat4x4_t *)&kept_loaded);
#else
    memcpy(kept_top, *kept.top, sizeof(NJS_MATRIX));
    memcpy(kept_base, *_nj_base_matrix_ptr_, sizeof(NJS_MATRIX));
    memcpy(kept_view, _nj_view_matrix_, sizeof(NJS_MATRIX));
#endif
}

static void view_put(void)
{
    _nj_screen_ = kept.screen;
    _nj_2d_clip_[0] = kept.clip[0];
    _nj_2d_clip_[1] = kept.clip[1];
    _nj_near_clip_ = kept.near_clip;
    _nj_far_clip_ = kept.far_clip;
    _nj_current_matrix_ptr_ = kept.top;
    _nj_stack_size_ = kept.depth;
#ifdef DREAMCAST
    /* faster: SH4ZAM's pair moves, as view_get's */
    zam_copy_matrix(kept.top, &kept_top);
    zam_copy_matrix(_nj_base_matrix_ptr_, &kept_base);
    zam_copy_matrix(&_nj_view_matrix_, &kept_view);
    shz_xmtrx_load_4x4((const shz_mat4x4_t *)&kept_loaded);
#else
    memcpy(*kept.top, kept_top, sizeof(NJS_MATRIX));
    memcpy(*_nj_base_matrix_ptr_, kept_base, sizeof(NJS_MATRIX));
    memcpy(_nj_view_matrix_, kept_view, sizeof(NJS_MATRIX));
#endif
}

void frame_begin(void)
{
    frame.start = syTmrGetCount();
    port_pad();
}

void present_step(int done, void (*draw)(void))
{
    Uint32 spent;
    unsigned long seed;
    Int pillarbox;

#ifdef PORT_PICTURES
    picture_step(done, frame_step_count);
#endif
    if (draw == NULL || frame_interval != HELD_BLANKS) {
        frame.refused = TRUE;
        return;
    }
    spent = syTmrDiffCount(frame.start, syTmrGetCount());
    frame.asked = TRUE;
    frame.count = frame_step_count;
    if (done == frame_step_count) {
        frame.steps = spent;
    }
    if (done != 1 || frame_step_count != SPLIT_STEPS) {
        return;
    }
    frame.first = spent;
    if (!engaged || !port_toggles[TOGGLE_FAST] || frame_render_off == TRUE) {
        return;
    }
    syTmrGenStop();
    seed = _rnext;
    view_get();
    present_first = TRUE;
    draw();
    present_first = FALSE;
    /* the picture ends as frame_end ends the frame's own, and pillarbox
     * stands again for the frame's second step and its picture */
    pillarbox = port_pillarbox;
    wide_end();
    readout_draw();
    port_pillarbox = pillarbox;
    view_put();
    _rnext = seed;
    njRenderStart();
    njFlipFrameBuffer();
    syTmrGenStart();
    frame.shown = TRUE;
}

/* TRUE where the PVR's last TA and last render each ran RENDER_ROOM(blank)
 * counts short of blank or more. Kamui's interrupts time both on TMU0, the
 * clock syTmrGetCount reads, and write them as they end */
static int pvr_fits(Uint32 blank)
{
    const volatile struct kmi_interrupt_statistics *timed =
        &kmiIntStatisticData;
    Uint32 most = blank - RENDER_ROOM(blank);

    return timed->ta_time <= most && timed->render_time <= most;
}

#ifdef PORT_PICTURES
/* A refusal on the second step ends engagement for the next frame.
 * It cannot take back a picture sent on the first. */
static enum picture_result disabled(void)
{
    if (frame.shown) {
        return PLAN_SPLIT;
    }
    if (!frame.asked || frame.refused) {
        return PLAN_UNOFFERED;
    }
    return frame_render_off == TRUE ? PLAN_RENDER_OFF : PLAN_OFF;
}

/* Name the first test the frame failed. A second read of the PVR's
 * times could already describe a different picture. */
static enum picture_result missed(Uint32 blank, Uint32 draw, Uint32 room,
                                  int late)
{
    if (late) {
        return PLAN_LATE;
    }
    if (frame.first + draw + room > blank) {
        return PLAN_FIRST;
    }
    if (frame.steps - frame.first + draw + room > blank) {
        return PLAN_SECOND;
    }
    return PLAN_PVR;
}
#endif

/* engage or end the split by the frame ending, as port.h says. busy is how
 * long the frame ran up to its wait, and overlay how long its end then took
 * to draw pillarbox's bands and the readout, which the first picture draws
 * too. a frame no loop offered the split, one a loop refused
 * at any step and one whose render is off start the count again, since
 * their times are no rendered frame's two pictures. a held frame of another
 * count of steps changes nothing */
static void split_plan(Uint32 busy, Uint32 overlay, int late)
{
    Uint32 blank =
        port_blank_rate() == PAL_BLANKS ? PAL_BLANK_COUNTS : BLANK_COUNTS;
    Uint32 room = ENGAGE_ROOM(blank);
    Uint32 draw;

    if (!port_toggles[TOGGLE_FAST] || !frame.asked || frame.refused ||
        frame_render_off == TRUE) {
        PLAN(disabled());
        engaged = FALSE;
        fit_run = 0;
        return;
    }
    if (frame.count != SPLIT_STEPS) {
        PLAN(frame.shown ? PLAN_SPLIT : PLAN_OTHER_STEPS);
        return;
    }
    if (engaged) {
        PLAN(frame.shown ? PLAN_SPLIT : PLAN_UNOFFERED);
        lasted++;
        if (lasted == SETTLE_FRAMES) {
            wait_next = SETTLE_FRAMES;
        }
        if (late != 0) {
            if (late_at[late_slot] != 0 &&
                lasted - late_at[late_slot] < SETTLE_FRAMES) {
                engaged = FALSE;
                wait_left = wait_next;
                wait_next =
                    wait_next * 2 < WAIT_MOST ? wait_next * 2 : WAIT_MOST;
                return;
            }
            late_at[late_slot] = lasted;
            late_slot = (late_slot + 1) % (LATE_LIMIT - 1);
        }
        return;
    }
    if (wait_left > 0) {
        PLAN(PLAN_RETRY);
        wait_left--;
        fit_run = 0;
        return;
    }
    /* each half holds a step and a draw the length of the frame's own with
     * its overlay, and each picture a TA and a render the length of the
     * PVR's last */
    draw = (busy > frame.steps ? busy - frame.steps : 0) + overlay;
    if (late == 0 && frame.first + draw + room <= blank &&
        frame.steps - frame.first + draw + room <= blank && pvr_fits(blank)) {
        if (++fit_run >= ENGAGE_FRAMES) {
            engaged = TRUE;
            fit_run = 0;
            lasted = 0;
            memset(late_at, 0, sizeof(late_at));
            late_slot = 0;
        }
        PLAN(engaged ? PLAN_ENGAGED : PLAN_WARMING);
    } else {
        PLAN(missed(blank, draw, room, late));
        fit_run = 0;
    }
}

void frame_end(Uint32 wait, int late)
{
    Uint32 began;
    Uint32 overlay = 0;

    readout_frame(late, frame.shown + (frame_render_off != TRUE));
    if (frame_render_off != TRUE) {
        began = syTmrGetCount();
        wide_end();
        readout_draw();
        overlay = syTmrDiffCount(began, syTmrGetCount());
    }
    split_plan(syTmrDiffCount(frame.start, wait), overlay, late);
    frame.asked = frame.refused = frame.shown = FALSE;
    wide_apply();
}
