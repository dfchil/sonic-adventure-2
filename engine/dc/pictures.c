/* Request to display history for the Dreamcast debugger. Timer 0 counts
 * down. Complementing it gives the same clock as syTmrGetCount without
 * calling a service in Kamui's interrupt. */
#include <kamui_internal.h>
#include "engine/dc/pictures.h"

#ifndef PICTURE_CLOCK
#define PICTURE_CLOCK (~*(volatile Uint32 *)0xffd8000c)
#endif

_Static_assert(sizeof(struct picture_history) == 2076, "picture dump layout");
#ifdef DREAMCAST
/* The debugger needs the name even in the final link-time compile. */
__attribute__((used, externally_visible))
#endif
volatile struct picture_history port_pictures;

/* One capture covers one continuous interval. A debugger clearing the
 * control word after a stop must not join two different intervals. */
static volatile int capture_ended;
static volatile int failed[KMI_FRAME_SLOTS];

static int recording(void)
{
    if (port_pictures.control == PICTURE_FROZEN) {
        capture_ended = TRUE;
    }
    return !capture_ended;
}

static Uint32 steps, requests;
static int middle;
static volatile Uint32 pictures[KMI_FRAME_SLOTS];
static Uint32 finished[KMI_FRAME_SLOTS];
static Uint32 selected, held;
static int stop;

/* An interrupt can land anywhere in the middle of a foreground write.
 * Each stream has a single writer. Invalidate the old sequence before
 * overwriting a record, then publish the new sequence and count last. */
static void record(volatile struct picture_record *records,
                   volatile Uint32 *count, Uint32 capacity, Uint32 mark,
                   Uint32 serial, Uint32 detail)
{
    Uint32 index = *count;
    volatile struct picture_record *entry = records + (index & (capacity - 1));

    if (index == 0) {
        port_pictures.tag = PICTURE_TAG;
    }
    entry->sequence = index;
    entry->tick = PICTURE_CLOCK;
    entry->mark = mark;
    entry->serial = serial;
    entry->detail = detail;
    entry->sequence = index + 1;
    *count = index + 1;
}

#define MAIN(mark, serial, detail)                                             \
    record(port_pictures.main, &port_pictures.main_count, PICTURE_MAIN, mark,  \
           serial, detail)
#define IRQ(mark, serial, detail)                                              \
    record(port_pictures.irq, &port_pictures.irq_count, PICTURE_IRQ, mark,     \
           serial, detail)
#define AT_SLOT(mark, slot) ((mark) | ((slot) << 8))

void picture_step(Uint32 done, Uint32 total)
{
    steps++;
    middle = done == 1;
    if (recording()) {
        port_pictures.steps++;
        MAIN(PICTURE_STEP, steps, done | (total << 8));
    }
}

void picture_result(enum picture_result result, int late)
{
    middle = FALSE;
    if (recording()) {
        port_pictures.frames++;
        port_pictures.results[result]++;
        if (result == PLAN_SPLIT) {
            port_pictures.splits++;
        }
        if (late > 0) {
            port_pictures.late_frames++;
        }
        MAIN(PICTURE_RESULT, steps, result | ((Uint32)late << 8));
        if (late > 0 && (port_pictures.control & PICTURE_ON_LATE)) {
            capture_ended = TRUE;
            port_pictures.control = PICTURE_FROZEN;
        }
    }
}

void picture_request(Uint32 slot)
{
    failed[slot] = FALSE;
    pictures[slot] = ++requests;
    if (recording()) {
        port_pictures.requests++;
        MAIN(AT_SLOT(PICTURE_REQUEST, slot), requests, steps);
    }
}

void picture_overflow(Uint32 slot)
{
    failed[slot] = TRUE;
}

void picture_flip(Uint32 slot)
{
    if (recording()) {
        port_pictures.flips++;
        MAIN(AT_SLOT(PICTURE_FLIP, slot), pictures[slot], middle);
    }
}

void picture_blank(Uint32 pending)
{
    if (recording()) {
        port_pictures.blanks++;
        IRQ(PICTURE_BLANK, selected, pending);
    } else {
        held = 0;
    }
}

/* Read these before frames_busy can reset a timed-out unit. A write
 * slot is itself an even state, so even an idle TA and renderer can
 * leave the display waiting on the game. */
Uint32 picture_busy(Sint32 ending)
{
    int slot, writing = FALSE, render = FALSE, ta = FALSE;

    if (kmiDeviceExtension.slots_held) {
        return HOLD_SLOTS;
    }
    if (kmiDeviceExtension.texture_render) {
        return HOLD_TEXTURE;
    }
    for (slot = 0; slot < KMI_FRAME_SLOTS; slot++) {
        switch (kmiDeviceExtension.slot_state[slot]) {
        case KMI_FRAME_TA:
            ta = TRUE;
            break;
        case KMI_FRAME_RENDERING:
            render = TRUE;
            break;
        case KMI_FRAME_WRITING:
            writing = TRUE;
            break;
        }
    }
    /* A zero timeout clears render_busy unless the TSP end is
     * already pending. With no slot the latch alone can hold. */
    render = render ? ending >= 0 || kmiDeviceExtension.render_timeout != 0
                    : kmiDeviceExtension.render_busy != 0;
    if (ta || render) {
        return (writing ? ALSO_WRITING : 0) |
               (ta ? (render ? HOLD_BOTH : HOLD_TA) : HOLD_RENDER);
    }
    return HOLD_WRITING;
}

void picture_hold(Uint32 reason)
{
    Uint32 kind = reason & 255;

    if (recording()) {
        port_pictures.holds[kind]++;
        if (kind != HOLD_FIELD && kind != HOLD_INTERVAL) {
            if (++held > port_pictures.longest) {
                port_pictures.longest = held;
            }
        }
        IRQ(PICTURE_HOLD, selected, reason);
        if (kind >= HOLD_TA && kind <= HOLD_BOTH &&
            (port_pictures.control & PICTURE_ON_BUSY)) {
            stop = TRUE;
        }
    }
}

void picture_select(Uint32 slot, int overflow)
{
    Uint32 kind = 0;
    Uint32 completed = finished[slot];

    /* A selection consumes the slot's finish even during a freeze. */
    selected = pictures[slot];
    finished[slot] = 0;
    held = 0;
    if (recording()) {
        if (overflow || failed[slot]) {
            port_pictures.overflows++;
            kind = 1;
        } else if (selected == 0 || completed != selected) {
            /* A timeout can mark a slot rendered without an end event. */
            port_pictures.recoveries++;
            kind = 2;
        } else {
            port_pictures.selections++;
        }
        IRQ(AT_SLOT(PICTURE_SELECT, slot), selected, kind);
    }
}

void picture_lists(Uint32 slot, Uint32 lists)
{
    if (recording()) {
        port_pictures.lists++;
        IRQ(AT_SLOT(PICTURE_LISTS, slot), pictures[slot], lists);
    }
}

void picture_start(Uint32 slot, Uint32 field)
{
    if (recording()) {
        port_pictures.starts++;
        IRQ(AT_SLOT(PICTURE_START, slot), pictures[slot], field);
    }
}

void picture_finish(Uint32 slot, Uint32 duration)
{
    finished[slot] = pictures[slot];
    if (recording()) {
        port_pictures.finishes++;
        IRQ(AT_SLOT(PICTURE_FINISH, slot), finished[slot], duration);
    }
}

/* Stop only after logging list and render ends from this same interrupt. */
void picture_irq_end(void)
{
    if (stop) {
        stop = FALSE;
        capture_ended = TRUE;
        port_pictures.control = PICTURE_FROZEN;
    }
}
