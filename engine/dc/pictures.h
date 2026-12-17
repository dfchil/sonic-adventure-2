/* The frame loop and Kamui's interrupt write separate histories.
 * A request number stays with its slot until reuse. */
#ifndef ENGINE_DC_PICTURES_H
#define ENGINE_DC_PICTURES_H
#include <sg_xpt.h>

/* The recorder and tools/pictures.py agree on these word positions.
 * The oldest sequence can be missing during a wrap. The debugger
 * may freeze both histories with a single store to control. */
#define PICTURE_TAG 0x32504153U
#define PICTURE_ON_LATE 1
#define PICTURE_ON_BUSY 2
#define PICTURE_FROZEN 4
#define PICTURE_MAIN 32
#define PICTURE_IRQ 64

enum picture_mark {
    PICTURE_STEP = 1,
    PICTURE_REQUEST,
    PICTURE_FLIP,
    PICTURE_RESULT,
    PICTURE_BLANK,
    PICTURE_LISTS,
    PICTURE_START,
    PICTURE_FINISH,
    PICTURE_SELECT,
    PICTURE_HOLD
};

enum picture_result {
    PLAN_UNOFFERED,
    PLAN_SPLIT,
    PLAN_OFF,
    PLAN_RENDER_OFF,
    PLAN_OTHER_STEPS,
    PLAN_RETRY,
    PLAN_LATE,
    PLAN_FIRST,
    PLAN_SECOND,
    PLAN_PVR,
    PLAN_WARMING,
    PLAN_ENGAGED,
    PICTURE_RESULTS
};

enum picture_hold {
    HOLD_FIELD,
    HOLD_INTERVAL,
    HOLD_SLOTS,
    HOLD_TEXTURE,
    HOLD_TA,
    HOLD_RENDER,
    HOLD_BOTH,
    HOLD_EMPTY,
    HOLD_WRITING,
    PICTURE_HOLDS
};
/* A writer and the PVR may both be keeping a blank from selecting. */
#define ALSO_WRITING 0x100

struct picture_record {
    Uint32 sequence, tick, mark, serial, detail;
};

struct picture_history {
    Uint32 control, main_count, irq_count, tag;
    Uint32 steps, requests, frames, splits, late_frames;
    Uint32 blanks, selections, overflows, recoveries;
    Uint32 holds[PICTURE_HOLDS], longest;
    Uint32 results[PICTURE_RESULTS];
    Uint32 flips, lists, starts, finishes;
    struct picture_record main[PICTURE_MAIN], irq[PICTURE_IRQ];
};
extern volatile struct picture_history port_pictures;

/* Foreground. Only a request between the first step and the frame's
 * result belongs to the intermediate picture. */
void picture_step(Uint32 done, Uint32 total);
void picture_result(enum picture_result result, int late);
void picture_request(Uint32 slot);
void picture_overflow(Uint32 slot);
void picture_flip(Uint32 slot);

/* Interrupt. Each blank has one outcome, including a deliberate skip
 * for the second field or the interval countdown. */
void picture_blank(Uint32 pending);
Uint32 picture_busy(Sint32 ending);
void picture_hold(Uint32 reason);
void picture_select(Uint32 slot, int overflow);
void picture_lists(Uint32 slot, Uint32 lists);
void picture_start(Uint32 slot, Uint32 field);
void picture_finish(Uint32 slot, Uint32 duration);
void picture_irq_end(void);

#endif
