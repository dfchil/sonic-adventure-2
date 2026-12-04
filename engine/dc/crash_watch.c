/* the crash screen's installation: its exception vectors, its watch for a
 * hang on the vblank chain, and its watch on that watch from timer 1. each
 * image that links the screen has its own copy, with its own counts and saved
 * vectors */
#include "crash.h"

#include <machine.h>
#include <sg_chain.h>
#include <shinobi.h>

#include "crash_report.h"

/* a hang is a scanout base unchanged for HANG_VBLANKS vblanks. the watch
 * reports it then, and every HANG_AGAIN vblanks after until the base changes */
#define HANG_VBLANKS 1800
#define HANG_AGAIN 30
/* the highest priority syChainAddHandler takes. a chain calls its handlers by
 * ascending priority, so hang_vblank runs last */
#define CHAIN_PRIORITY 0x7fffffff

/* a stall is STALL_TICKS ticks of timer 1, a second apart, with no call of
 * hang_vblank between them. the tick reports it then, and at each tick after
 * until hang_vblank runs. timer 1 counts the 50 MHz peripheral clock over
 * 1,024, which is TICK_COUNTS counts a second, and underflows after its
 * constant's count and one more */
#define STALL_TICKS 10
#define TICK_COUNTS 48828
/* the timer unit's start register, and timer 1's constant, count and control
 * registers, by their SH-4 names. TCR1's UNF stays set from an underflow until
 * a write clears it, and UNIE lets the underflow raise the interrupt. IPRA's
 * TICK_PRIORITY field is timer 1's priority: 15, the highest, above each
 * interrupt the game takes. off the console, a test stands in for each
 * register. it defines a variable, crash_ before the register's name in small
 * letters, and then includes this file's text */
#ifdef DREAMCAST
#define TSTR (*(volatile Uint8 *)0xffd80004)
#define TCOR1 (*(volatile Uint32 *)0xffd80014)
#define TCNT1 (*(volatile Uint32 *)0xffd80018)
#define TCR1 (*(volatile Uint16 *)0xffd8001c)
#define IPRA (*(volatile Uint16 *)0xffd00004)
#else
extern Uint8 crash_tstr;
extern Uint32 crash_tcor1;
extern Uint32 crash_tcnt1;
extern Uint16 crash_tcr1;
extern Uint16 crash_ipra;
#define TSTR crash_tstr
#define TCOR1 crash_tcor1
#define TCNT1 crash_tcnt1
#define TCR1 crash_tcr1
#define IPRA crash_ipra
#endif
#define STR1 0x02
#define UNF 0x0100
#define UNIE 0x0020
#define TICK_PRIORITY 0x0f00

/* the offsets from VBR of the vectors the CPU enters for a general exception
 * and for a TLB miss. syIntInit copies Shinobi's exception stub to each. the
 * screen takes every exception at them: the game handles none */
static const Uint32 vector_offsets[] = {0x100, 0x400};
#define VECTORS (sizeof vector_offsets / sizeof vector_offsets[0])
/* the words each vector held before crash_install copied crash_vector over
 * them */
static Uint32 replaced[VECTORS][CRASH_VECTOR_WORDS];

/* the interrupts' codes: NMI's, then each from FIRST_INTERRUPT up to
 * INTERRUPTS_END, CODE_STEP apart. syIntInit gives each syIntBrkRteRte, and
 * the game puts its own handler in the words of those it takes: Kamui's at
 * level 6, the chains' at level 4, and the timers' and the serial port's.
 * syIntBrkRteRte leaves an interrupt by returning to the code it stopped. an
 * interrupt whose source holds it, as each source here does until its handler
 * clears its flag, comes again at once, and the game runs no further */
#define FIRST_INTERRUPT 0x200
#define INTERRUPTS_END 0x800
#define CODE_STEP 0x20
#define INTERRUPTS (1 + (INTERRUPTS_END - FIRST_INTERRUPT) / CODE_STEP)
/* the code of interrupt i, from 0 */
#define INTERRUPT(i)                                                           \
    ((i) == 0 ? (Sint32)CRASH_NMI                                              \
              : (Sint32)(FIRST_INTERRUPT + (((i) - 1) * CODE_STEP)))
/* TRUE for each interrupt whose syIntBrkRteRte crash_install replaced */
static Uint8 taken[INTERRUPTS];
/* the crash_install calls that crash_remove has yet to undo */
static int installs;
/* TRUE while the screen holds timer 1, and its interrupt's word and IPRA's
 * field for it before the screen took them */
static int ticking;
static Uint32 replaced_tick;
static Uint16 replaced_priority;
/* hang_vblank's calls, which a tick reads, then hang_vblank's calls as the
 * last tick found them, and the ticks since they last changed */
static volatile Uint32 vblanks;
static Uint32 ticked;
static Uint32 stalled;
/* the number syChainAddHandler gave hang_vblank, or 0 for none */
static SYCHAIN chain;

/* the buffer FB_R_SOF1 last named */
static Uint32 shown;
/* the vblanks since shown changed */
static Uint32 idle;
/* the vblanks until the hang is reported again, or 0 before its first report */
static Uint32 again;

static void hang_vblank(void *arg)
{
    Uint32 buffer = crash_scanout();

    (void)arg;
    vblanks++;
    if (buffer != shown) {
        shown = buffer;
        idle = 0;
        again = 0;
        return;
    }
    if (++idle < HANG_VBLANKS) {
        return;
    }
    if (again != 0 && --again != 0) {
        return;
    }
    again = HANG_AGAIN;
    crash_capture_hang(idle);
}

void crash_tick(uint32_t code, uint32_t frame)
{
    (void)code;
    TCR1 &= ~UNF;
    if (chain == 0 || vblanks != ticked) {
        ticked = vblanks;
        stalled = 0;
        return;
    }
    if (++stalled >= STALL_TICKS) {
        crash_capture_stall(stalled, frame);
    }
}

/* take timer 1 where its interrupt's word still holds syIntBrkRteRte, as
 * syIntInit left it, and the timer is stopped. syTmrInt1Set writes the word
 * for the game's handler, and another copy of the screen its own, and code
 * that polls the timer starts it. whatever TCR1 holds then, from the boot ROM
 * or a poll that ended, is no one's, and start_ticks writes all of it. the
 * timer then ticks once a second, at TICK_PRIORITY */
static void start_ticks(void)
{
    if ((TSTR & STR1) ||
        USER_VECT(SYD_INT_EVENT_TUNI1) != (Uint32)syIntBrkRteRte) {
        return;
    }
    ticking = TRUE;
    ticked = vblanks;
    stalled = 0;
    TSTR &= ~STR1;
    replaced_tick = USER_VECT(SYD_INT_EVENT_TUNI1);
    USER_VECT(SYD_INT_EVENT_TUNI1) = (Uint32)crash_tick_entry;
    /* read TCR1 before writing 0 to UNF per SH-4 TMU specification */
    (void)TCR1;
    TCR1 = SYD_TMR_CLOCK_P1024 | UNIE;
    TCOR1 = TICK_COUNTS - 1;
    TCNT1 = TICK_COUNTS - 1;
    replaced_priority = IPRA & TICK_PRIORITY;
    IPRA |= TICK_PRIORITY;
    TSTR |= STR1;
}

/* stop timer 1 and its interrupt, and give back what start_ticks took. a
 * handler that has since taken the interrupt's word, as syTmrInt1Set's after
 * syTmrInt1Cancel, has taken the timer with it: its start bit, control, count
 * and priority are the handler's then, and stay */
static void stop_ticks(void)
{
    if (!ticking) {
        return;
    }
    ticking = FALSE;
    if (USER_VECT(SYD_INT_EVENT_TUNI1) != (Uint32)crash_tick_entry) {
        return;
    }
    TSTR &= ~STR1;
    (void)TCR1;
    TCR1 = 0;
    IPRA = (IPRA & ~TICK_PRIORITY) | replaced_priority;
    USER_VECT(SYD_INT_EVENT_TUNI1) = replaced_tick;
}

/* vector i's words */
static Uint32 *vector_at(Uint32 i)
{
    return (Uint32 *)((Uint8 *)get_vbr() + vector_offsets[i]);
}

/* whether the words at at are this copy's crash_vector */
static int holds_vector(const Uint32 *at)
{
    Uint32 w;

    for (w = 0; w < CRASH_VECTOR_WORDS; w++) {
        if (at[w] != crash_vector[w]) {
            return FALSE;
        }
    }
    return TRUE;
}

/* write from's words over vector i's, and write them back from the operand
 * cache. the CPU fetches a vector's code from memory, through the instruction
 * cache, which the caller then invalidates */
static void write_vector(Uint32 i, const Uint32 *from)
{
    Uint32 *at = vector_at(i);
    Uint32 w;

    for (w = 0; w < CRASH_VECTOR_WORDS; w++) {
        at[w] = from[w];
    }
    syCacheOCWB(at, CRASH_VECTOR_WORDS * sizeof(Uint32));
}

void crash_install(void)
{
    Uint16 mask = get_imask();
    Uint32 i;
    Uint32 w;

    set_imask(IMASK_ALL);
    if (installs++ == 0) {
        for (i = 0; i < VECTORS; i++) {
            for (w = 0; w < CRASH_VECTOR_WORDS; w++) {
                replaced[i][w] = vector_at(i)[w];
            }
            write_vector(i, crash_vector);
        }
        syCacheICI();
        /* timer 1's word then holds crash_tick_entry, where the screen takes
         * the timer, and the loop below leaves it */
        start_ticks();
        /* a word that holds a handler stays: the game's, or another copy's
         * crash_entry */
        for (i = 0; i < INTERRUPTS; i++) {
            taken[i] = USER_VECT(INTERRUPT(i)) == (Uint32)syIntBrkRteRte;
            if (taken[i]) {
                USER_VECT(INTERRUPT(i)) = (Uint32)crash_entry;
            }
        }
        shown = crash_scanout();
        idle = 0;
        again = 0;
    }
    /* with the handler pool full, syChainAddHandler returns 0, and the next
     * install tries again. the vectors work without the watch */
    if (chain == 0) {
        chain = syChainAddHandler(SYD_CHAIN_EVENT_IML6_VBLANK, hang_vblank,
                                  CHAIN_PRIORITY, NULL);
    }
    set_imask(mask);
}

void crash_remove(void)
{
    Uint16 mask = get_imask();
    Uint32 i;

    set_imask(IMASK_ALL);
    if (installs != 0 && --installs == 0) {
        if (chain != 0) {
            syChainDeleteHandler(chain);
            chain = 0;
        }
        for (i = 0; i < VECTORS; i++) {
            if (holds_vector(vector_at(i))) {
                write_vector(i, replaced[i]);
            }
        }
        syCacheICI();
        for (i = 0; i < INTERRUPTS; i++) {
            if (taken[i] && USER_VECT(INTERRUPT(i)) == (Uint32)crash_entry) {
                USER_VECT(INTERRUPT(i)) = (Uint32)syIntBrkRteRte;
            }
        }
        stop_ticks();
    }
    set_imask(mask);
}
