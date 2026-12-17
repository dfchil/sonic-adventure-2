/* Drive the real Kamui interrupt handler with a register bus in RAM.
 * No rasterization is needed. Only the device's transitions between
 * slots can tell us when the display chose the submitted picture. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <kamui_buffer.h>
#include "engine/dc/port.h"
#include "system/frame.h"

static KMUINT32 bus[0x10000 / 4];
static KMDWORD wide_bus[0x10000 / 4];
#define REG32(address) bus[((address) & 0xffff) / 4]
#define REG_LONG(address) wide_bus[((address) & 0xffff) / 4]
#include "sdk/ninja/interupt_kamui_lib.c"
#define PICTURE_CLOCK ((Uint32)~TCNT0)
#include "engine/dc/pictures.c"

volatile struct kmi_device_extension kmiDeviceExtension;
static struct kmi_list_bases bases;
struct kmi_list_bases *kmiVertexBuff = &bases;
KMDWORD **kmiCurrentVertexBuff;
static KMDWORD packet[PACKET_WORDS];
static int rebuilds;

void fixture_held_frame(Uint32 first, Uint32 second, Uint32 draw, int blanks);
void fixture_frame(int blanks);
void fixture_step_draw(void);
void fixture_set_pvr(Uint32 ta, Uint32 render);

void kmiExCallBackFunc(PKMCALLBACKFUNC callback, void *arg)
{
    if (callback) {
        callback(arg);
    }
}
void kmiFlipVertexBuffer(KMDWORD bank)
{
}
void kmiMemCopy4(void *dst, const void *src, KMDWORD size)
{
    assert(0);
}
void kmiMemCopy8(KMDWORD *dst, const KMDWORD *src, KMDWORD size)
{
    assert(0);
}
void kmiFatalErrorEntry(KMDWORD code)
{
    assert(0);
}
KMINT32 kmiDMAHazardReset(void)
{
    return 0;
}
KMINT32 kmiExecuteDMAChain(void)
{
    return 0;
}
KMSTATUS kmQueryFinishFlushVertexBuffer(void)
{
    return KMSTATUS_SUCCESS;
}
KMINT32 kmiWriteRegister(KMDWORD reg, KMDWORD value)
{
    return 0;
}
KMDWORD kmiReadRegister(KMDWORD reg)
{
    return 0;
}

KMUINT32 kmiDMAtoTARequest(KMDWORD target, const KMDWORD *source, KMUINT32 size,
                           KMDWORD flags, KMI_DMA_HANDLE **handle)
{
    assert(0);
    return 0;
}

void kmiCreateRegionArray(KMDWORD width, KMDWORD height, KMDWORD slot,
                          KMINT32 unused, KMINT32 bank, KMDWORD order)
{
    rebuilds++;
}

#define DEVICE kmiDeviceExtension
#define TRACE port_pictures

static void interrupt(Uint32 bits)
{
    TCNT0 -= 100;
    NORMAL_STATUS = bits;
    ERROR_PENDING = 0;
    assert(kmiInterruptHandlerSH() == 0);
}

static void blank(void *arg)
{
    assert(DEVICE.flip_pending);
    interrupt(VBLANK);
}

static void lists(void)
{
    DEVICE.lists_sent = LIST_BIT(KM_OPAQUE_POLYGON);
    interrupt(OPAQUE_END);
    assert(DEVICE.slot_state[DEVICE.ta_slot] == KMI_FRAME_TA_DONE);
}

static void submit(void)
{
    assert(kmRender() == KMSTATUS_SUCCESS);
    assert(kmFlipFrameBuffer() == KMSTATUS_SUCCESS);
}

static void publications(void)
{
    assert(TRACE.main_count ==
           TRACE.steps + TRACE.frames + TRACE.requests + TRACE.flips);
    assert(TRACE.irq_count ==
           2 * TRACE.blanks + TRACE.lists + TRACE.starts + TRACE.finishes);
}

static void pair(void)
{
    int i;

    KMI_RESET_SLOTS();
    DEVICE.render_timeout = DEVICE.vertex_timeout = 10;
    DEVICE.capabilities = KMI_CAN_READ_ITP_CURRENT | KMI_CAN_READ_SYNC;
    DEVICE.fb_start[0] = 0x100000;
    DEVICE.fb_start[1] = 0x200000;
    DEVICE.callback[WAIT_VSYNC_CALLBACK].function = blank;
    TA_ITP_CURRENT = (KMDWORD)packet - VIEW_32BIT;
    TCNT0 = 300;
    /* Queue empty lists to let the wait callback supply the blank.
     * The first three frames train the split. The fourth issues an
     * intermediate request, then the frame issues its own. */
    port_toggles[TOGGLE_FAST] = TRUE;
    frame_begin();
    for (i = 0; i < 4; i++) {
        fixture_held_frame(4000, 4000, 5000, 2);
    }
    assert(TRACE.results[PLAN_WARMING] == 2);
    assert(TRACE.results[PLAN_ENGAGED] == 1);
    assert(TRACE.splits == 1 && TRACE.steps == 8 && TRACE.requests == 1);
    lists();
    submit();
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERING);
    lists();
    /* End pending at the blank. The handler first holds, then
     * completes slot 0. It can select it only on a later blank. */
    interrupt(VBLANK | RENDER_END);
    assert(TRACE.holds[HOLD_RENDER] == 1);
    assert(TRACE.selections == 0 && FB_READ_START1 == 0);
    submit();
    assert(FB_READ_START1 == DEVICE.fb_start[0]);
    assert(TRACE.requests == 3 && TRACE.selections == 1);
    assert(TRACE.blanks == 4 && TRACE.holds[HOLD_EMPTY] == 2);
    assert(TRACE.longest == 3);
    assert(TRACE.flips == 3 && TRACE.lists == 2 && TRACE.starts == 2 &&
           TRACE.finishes == 1);
    publications();
    assert(fwrite((const void *)&TRACE, sizeof(TRACE), 1, stdout) == 1);
}

static int callback_order[] = {END_RENDER_CALLBACK, VSYNC_CALLBACK,
                               END_VERTEX_CALLBACK};
static int callbacks;

static void note_callback(void *arg)
{
    assert(callbacks < 3 && arg == &callback_order[callbacks]);
    assert(DEVICE.slot_state[DEVICE.render_slot] == KMI_FRAME_RENDERED);
    assert(DEVICE.slot_state[DEVICE.ta_slot] == KMI_FRAME_TA_DONE);
    callbacks++;
}

static void simultaneous_ends(void)
{
    struct picture_history frozen;
    Uint32 next = TRACE.irq_count;
    int i;

    for (i = 0; i < 3; i++) {
        DEVICE.callback[callback_order[i]].function = note_callback;
        DEVICE.callback[callback_order[i]].argument = &callback_order[i];
    }
    TRACE.control = PICTURE_ON_BUSY;
    DEVICE.lists_sent = LIST_BIT(KM_OPAQUE_POLYGON);
    interrupt(VBLANK | RENDER_END | OPAQUE_END);
    assert(callbacks == 3);
    for (i = 0; i < 3; i++) {
        DEVICE.callback[callback_order[i]].function = NULL;
    }
    assert(TRACE.irq_count == next + 4);
    assert(TRACE.irq[next + 1].detail == (HOLD_BOTH | ALSO_WRITING));
    assert((TRACE.irq[next + 2].mark & 255) == PICTURE_FINISH);
    assert((TRACE.irq[next + 3].mark & 255) == PICTURE_LISTS);
    assert(TRACE.control == PICTURE_FROZEN);
    frozen = TRACE;
    /* Neither stream can change the dump. The game still submits
     * picture 4 and selects picture 2 while the recorder is stopped. */
    submit();
    fixture_frame(2);
    assert(FB_READ_START1 == DEVICE.fb_start[1]);
    assert(memcmp(&frozen, (const void *)&TRACE, sizeof(frozen)) == 0);
    TRACE.control = 0;
    picture_blank(0);
    assert(TRACE.blanks == frozen.blanks);
    capture_ended = FALSE;
}

static void reset_slots(void)
{
    KMI_RESET_SLOTS();
    DEVICE.render_busy = DEVICE.ta_busy = 0;
    DEVICE.render_timeout = DEVICE.vertex_timeout = 10;
    slot_busy = 0;
}

static void holds(void)
{
    Uint32 i, count;

    reset_slots();
    DEVICE.display_mode = KMI_INTERLACE;
    SYNC_STATUS = SYNC_FIELD;
    interrupt(VBLANK);
    SYNC_STATUS = 0;
    DEVICE.vsync_remaining = 1;
    interrupt(VBLANK);
    assert(TRACE.holds[HOLD_FIELD] == 1 && TRACE.holds[HOLD_INTERVAL] == 1);
    DEVICE.slots_held = 1;
    interrupt(VBLANK);
    DEVICE.slots_held = 0;
    DEVICE.texture_render = 1;
    interrupt(VBLANK);
    DEVICE.texture_render = 0;
    assert(TRACE.holds[HOLD_SLOTS] == 1 && TRACE.holds[HOLD_TEXTURE] == 1);

    /* An even slot alone holds a blank, even after ta_busy clears.
     * A rendering slot with a zero timeout instead completes at once.
     * Only the simultaneous writer keeps that blank from selecting. */
    DEVICE.slot_state[0] = KMI_FRAME_TA;
    interrupt(VBLANK);
    assert(TRACE.holds[HOLD_TA] == 1);
    DEVICE.slot_state[0] = KMI_FRAME_WRITING;
    picture_request(1);
    DEVICE.slot_state[1] = KMI_FRAME_RENDERING;
    DEVICE.render_timeout = 0;
    DEVICE.render_busy = 1;
    interrupt(VBLANK);
    assert(TRACE.holds[HOLD_WRITING] == 1 && TRACE.longest == 4);
    assert(DEVICE.slot_state[1] == KMI_FRAME_RENDERED);
    DEVICE.slot_state[0] = KMI_FRAME_FREE;
    interrupt(VBLANK);
    assert(TRACE.recoveries == 1 && TRACE.selections == 1);
    picture_request(0);
    DEVICE.ta_slot = 0;
    DEVICE.ta_busy = 1;
    DEVICE.slot_state[0] = KMI_FRAME_TA;
    NORMAL_STATUS = 0;
    ERROR_PENDING = ISP_OVERFLOW;
    assert(kmiInterruptHandlerSH() == 0);
    interrupt(VBLANK);
    assert(TRACE.overflows == 1 && TRACE.selections == 1);
    for (i = 0; i < PICTURE_IRQ; i++) {
        interrupt(VBLANK);
    }
    assert(TRACE.longest == PICTURE_IRQ);
    count = TRACE.selections + TRACE.overflows + TRACE.recoveries;
    for (i = 0; i < PICTURE_HOLDS; i++) {
        assert(TRACE.holds[i]);
        count += TRACE.holds[i];
    }
    assert(TRACE.blanks == count);
    for (i = 0; i < PICTURE_IRQ; i++) {
        count = TRACE.irq_count - i;
        assert(TRACE.irq[(count - 1) % PICTURE_IRQ].sequence == count);
    }
}

/* Put an empty submission past the TA so a blank can start it. */
static Uint32 ready(Uint32 slot)
{
    DEVICE.write_slot = slot;
    assert(kmRender() == KMSTATUS_SUCCESS);
    DEVICE.slot_state[slot] = KMI_FRAME_TA_DONE;
    return TRACE.main[(TRACE.main_count - 1) % PICTURE_MAIN].serial;
}

/* The game sets the timeout to ten checks. Zero takes a separate
 * reset path that can start a successor before handling the old end. */
static void interrupted_render(int timeout, int successor)
{
    Uint32 selected = TRACE.selections;
    Uint32 recovered = TRACE.recoveries;
    Uint32 finished = TRACE.finishes;
    Uint32 waits = TRACE.holds[HOLD_RENDER];
    Uint32 timeouts = kmiIntStatisticData.render_timeouts;
    Uint32 first, second = 0;
    struct picture_record end;
    int i;

    reset_slots();
    first = ready(0);
    interrupt(VBLANK);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERING);
    if (successor) {
        second = ready(1);
    }
    DEVICE.render_timeout = timeout;
    for (i = 0; i < timeout; i++) {
        interrupt(VBLANK);
    }
    rebuilds = 0;
    SOFT_RESET = 99;
    interrupt(VBLANK | RENDER_END);
    assert(kmiIntStatisticData.render_timeouts == timeouts);
    assert(!rebuilds && SOFT_RESET == 99);
    assert(!DEVICE.render_busy && DEVICE.render_slot == 0);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    assert(DEVICE.slot_state[1] ==
           (successor ? KMI_FRAME_TA_DONE : KMI_FRAME_FREE));
    assert(kmiIntStatisticData.render_time == (timeout + 1) * 100);
    assert(TRACE.holds[HOLD_RENDER] == waits + timeout + 1);
    assert(TRACE.selections == selected && TRACE.finishes == finished + 1);
    end = TRACE.irq[(TRACE.irq_count - 1) % PICTURE_IRQ];
    assert(end.mark == PICTURE_FINISH && end.serial == first);
    assert(end.detail == kmiIntStatisticData.render_time);
    interrupt(VBLANK);
    assert(TRACE.selections == selected + 1 && TRACE.recoveries == recovered);
    if (successor) {
        assert(DEVICE.slot_state[1] == KMI_FRAME_RENDERING);
        interrupt(RENDER_END);
        end = TRACE.irq[(TRACE.irq_count - 1) % PICTURE_IRQ];
        assert(end.mark == AT_SLOT(PICTURE_FINISH, 1));
        assert(end.serial == second && end.detail == 100);
        interrupt(VBLANK);
        assert(TRACE.finishes == finished + 2 &&
               TRACE.selections == selected + 2);
    } else {
        /* A duplicate end cannot earn a second completion. */
        interrupt(RENDER_END);
        interrupt(VBLANK);
        assert(TRACE.finishes == finished + 1 &&
               TRACE.selections == selected + 1);
        assert(TRACE.recoveries == recovered);
    }
}

static void real_timeouts(void)
{
    Uint32 timeouts = kmiIntStatisticData.render_timeouts;
    Uint32 transfers = kmiIntStatisticData.ta_timeouts;
    Uint32 recovered = TRACE.recoveries;
    int i;

    /* Without an end, the eleventh check still resets both banks. */
    reset_slots();
    ready(0);
    interrupt(VBLANK);
    rebuilds = 0;
    for (i = 0; i <= DEVICE.render_timeout; i++) {
        interrupt(VBLANK);
    }
    assert(kmiIntStatisticData.render_timeouts == timeouts + 1);
    assert(rebuilds == 2 && DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    interrupt(VBLANK);
    assert(TRACE.recoveries == recovered + 1);

    /* An end on slot zero must still let a TA timeout free slot one. */
    reset_slots();
    ready(0);
    interrupt(VBLANK);
    DEVICE.ta_slot = 1;
    DEVICE.slot_state[1] = KMI_FRAME_TA;
    DEVICE.ta_busy = 1;
    DEVICE.vertex_timeout = DEVICE.render_timeout = 0;
    interrupt(VBLANK | RENDER_END);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    assert(DEVICE.slot_state[1] == KMI_FRAME_FREE && !DEVICE.ta_busy);
    assert(kmiIntStatisticData.ta_timeouts == transfers + 1);
    assert(kmiIntStatisticData.render_timeouts == timeouts + 1);
}

static void plans(void)
{
    Uint32 i, count;

    fixture_frame(2);
    port_toggles[TOGGLE_FAST] = FALSE;
    fixture_held_frame(4000, 4000, 5000, 2);
    port_toggles[TOGGLE_FAST] = TRUE;
    frame_render_off = TRUE;
    fixture_held_frame(4000, 4000, 5000, 2);
    frame_render_off = FALSE;
    frame_step_count = 3;
    for (i = 1; i <= 3; i++) {
        present_step(i, fixture_step_draw);
    }
    fixture_frame(2);
    fixture_held_frame(10000, 2000, 3500, 2);
    fixture_held_frame(2000, 10000, 3500, 2);
    fixture_set_pvr(13000, 0);
    fixture_held_frame(4000, 4000, 5000, 2);
    fixture_set_pvr(0, 0);
    TRACE.control = PICTURE_ON_LATE;
    fixture_held_frame(4000, 4000, 5000, 3);
    assert(TRACE.control == PICTURE_FROZEN && TRACE.results[PLAN_LATE] == 1);
    TRACE.control = 0;
    capture_ended = FALSE;
    for (i = 0; i < ENGAGE_FRAMES; i++) {
        fixture_held_frame(4000, 4000, 5000, 2);
    }
    for (i = 0; i < LATE_LIMIT; i++) {
        reset_slots();
        fixture_held_frame(4000, 4000, 5000, 3);
    }
    /* The late picture still went out. The retry is one frame later. */
    assert(TRACE.splits == LATE_LIMIT + 1 && !TRACE.results[PLAN_RETRY]);
    fixture_held_frame(4000, 4000, 5000, 2);
    count = 0;
    for (i = 0; i < PICTURE_RESULTS; i++) {
        assert(TRACE.results[i]);
        count += TRACE.results[i];
    }
    assert(TRACE.frames == count && TRACE.splits == TRACE.results[PLAN_SPLIT]);
    assert(TRACE.main_count > PICTURE_MAIN);
    for (i = 0; i < PICTURE_MAIN; i++) {
        count = TRACE.main_count - i;
        assert(TRACE.main[(count - 1) % PICTURE_MAIN].sequence == count);
    }
}

static void interrupt_owners(void)
{
    Uint32 done = TRACE.finishes;
    Uint32 timeouts = kmiIntStatisticData.ta_timeouts;
    Uint32 lists_before = TRACE.lists;
    int i;

    reset_slots();
    ready(0);
    interrupt(VBLANK);
    ready(1);
    DEVICE.render_timeout = 1;
    interrupt(VBLANK);
    interrupt(VBLANK);
    interrupt(VBLANK | RENDER_END);
    assert(DEVICE.render_slot == 1 && DEVICE.render_busy);
    assert(DEVICE.slot_state[1] == KMI_FRAME_RENDERING &&
           TRACE.finishes == done);
    interrupt(RENDER_END);
    assert(TRACE.finishes == done + 1);

    reset_slots();
    DEVICE.ta_slot = 0;
    DEVICE.ta_busy = 1;
    DEVICE.slot_state[0] = KMI_FRAME_TA;
    DEVICE.lists_sent =
        LIST_BIT(KM_OPAQUE_POLYGON) | LIST_BIT(KM_TRANS_POLYGON);
    DEVICE.lists_done = 0;
    kmiIntStatisticData.ta_wait = 0;
    for (i = 0; i < DEVICE.vertex_timeout; i++) {
        interrupt(VBLANK);
    }
    interrupt(VBLANK | OPAQUE_END | TRANS_END);
    assert(!DEVICE.ta_busy && DEVICE.slot_state[0] == KMI_FRAME_TA_DONE);
    assert(kmiIntStatisticData.ta_timeouts == timeouts);
    interrupt(OPAQUE_END);
    assert(TRACE.lists == lists_before + 1);
    ERROR_PENDING = ISP_OVERFLOW;
    NORMAL_STATUS = 0;
    kmiInterruptHandlerSH();
    assert(DEVICE.slot_state[0] == KMI_FRAME_TA_DONE);

    reset_slots();
    DEVICE.ta_busy = 1;
    DEVICE.slot_state[0] = KMI_FRAME_TA;
    DEVICE.vertex_timeout = 0;
    DEVICE.lists_done = 0;
    interrupt(VBLANK | OPAQUE_END);
    assert(!DEVICE.ta_busy && kmiIntStatisticData.ta_timeouts == timeouts + 1);
    DEVICE.slot_state[1] = KMI_FRAME_QUEUED;
    interrupt(VBLANK | TRANS_END);
    assert(DEVICE.ta_busy && DEVICE.ta_slot == 1 && DEVICE.lists_done == 0);

    for (i = 0; i < 2; i++) {
        DEVICE.slot_state[1] = KMI_FRAME_TA;
        DEVICE.ta_busy = 1;
        DEVICE.lists_sent = LIST_BIT(KM_OPAQUE_POLYGON);
        DEVICE.lists_done = 0;
        NORMAL_STATUS = i ? OPAQUE_END : 0;
        ERROR_PENDING = ISP_OVERFLOW;
        kmiInterruptHandlerSH();
        if (!i) {
            interrupt(OPAQUE_END);
        }
        assert(!DEVICE.ta_busy && DEVICE.slot_state[1] == KMI_FRAME_OVERFLOW);
    }
    picture_request(1);
    picture_overflow(1);
    picture_finish(1, 10);
    done = TRACE.overflows;
    interrupt(VBLANK);
    assert(TRACE.overflows == done + 1);
}

int main(void)
{
    pair();
    simultaneous_ends();
    holds();
    plans();
    interrupted_render(10, TRUE);
    interrupted_render(0, TRUE);
    interrupted_render(0, FALSE);
    real_timeouts();
    interrupt_owners();
    publications();
    return 0;
}
