/* Drive the registered watchdog callback using in-memory vectors. */
#include <assert.h>

#include <sg_chain.h>
#include <shinobi.h>

#include "engine/dc/crash_report.h"

/* a word for each code to 0x820, by the code over 0x20 */
static Uint32 vectors[0x42];
/* VBR's words, to the end of the TLB miss vector's */
static Uint32 vbr[(0x400 / 4) + CRASH_VECTOR_WORDS];
/* the cache operations since written_back last read them, in order: the
 * offset from VBR of the vector each write-back covered, or INVALIDATED for an
 * invalidation of the instruction cache */
#define INVALIDATED 0
static Uint32 cache_ops[3];
static int cache_op_count;
static unsigned int interrupt_mask = 4;
static void (*vblank)(void *);
static SYCHAIN next_handle;
static int registrations;
static uint32_t scanout;
static uint32_t last_report;
static unsigned int reports;
/* the stalls crash_tick reported, and the last one's seconds and frame */
static unsigned int stalls;
static uint32_t last_stall;
static uint32_t last_frame;
/* the timer unit's registers. IPRA's other fields hold OTHER_PRIORITIES */
#define OTHER_PRIORITIES 0x00a5
Uint8 crash_tstr;
Uint32 crash_tcor1;
Uint32 crash_tcnt1;
Uint16 crash_tcr1;
Uint16 crash_ipra = OTHER_PRIORITIES;

#undef USER_VECT
#define USER_VECT(code) vectors[(code) >> 5]
#undef get_imask
#define get_imask() (interrupt_mask)
#undef set_imask
#define set_imask(mask) (interrupt_mask = (mask))
#undef get_vbr
#define get_vbr() ((void *)vbr)
#undef syCacheICI
#define syCacheICI() invalidate_instructions()

static void invalidate_instructions(void);

#include "engine/dc/crash_watch.c"

const uint32_t crash_vector[CRASH_VECTOR_WORDS] = {
    0xc0de0000, 0xc0de0001, 0xc0de0002, 0xc0de0003, 0xc0de0004};
/* the first word of Shinobi's stub at each vector, and of another copy's
 * crash_vector. each word after the first is one more */
#define STUB 0x51000000
#define OTHER_COPY 0x0c000000

/* a write-back covers a vector's words, under IMASK_ALL */
void syCacheOCWB(void *address, Uint32 size)
{
    assert(interrupt_mask == IMASK_ALL);
    assert(address == &vbr[0x100 / 4] || address == &vbr[0x400 / 4]);
    assert(size == sizeof crash_vector);
    assert(cache_op_count < (int)(sizeof cache_ops / sizeof cache_ops[0]));
    cache_ops[cache_op_count++] = (Uint32)((Uint8 *)address - (Uint8 *)vbr);
}

static void invalidate_instructions(void)
{
    assert(interrupt_mask == IMASK_ALL);
    assert(cache_op_count < (int)(sizeof cache_ops / sizeof cache_ops[0]));
    cache_ops[cache_op_count++] = INVALIDATED;
}

/* whether the cache operations since the last call were a write-back of the
 * vector at first, then of the one at second, then an invalidation of the
 * instruction cache. second is 0 for one write-back alone, and first too for
 * no operation at all. it forgets them */
static int written_back(Uint32 first, Uint32 second)
{
    Uint32 wanted[3];
    int count = 0;
    int held;
    int i;

    if (first != 0) {
        wanted[count++] = first;
        if (second != 0) {
            wanted[count++] = second;
        }
        wanted[count++] = INVALIDATED;
    }
    held = cache_op_count == count;
    for (i = 0; held && i < count; i++) {
        held = cache_ops[i] == wanted[i];
    }
    cache_op_count = 0;
    return held;
}

/* fill the vector at offset with first and the words after it */
static void fill_vector(Uint32 offset, Uint32 first)
{
    Uint32 w;

    for (w = 0; w < CRASH_VECTOR_WORDS; w++) {
        vbr[(offset / 4) + w] = first + w;
    }
}

/* whether the vector at offset holds first and the words after it, or
 * crash_vector where first is 0 */
static int vector_holds(Uint32 offset, Uint32 first)
{
    Uint32 w;

    for (w = 0; w < CRASH_VECTOR_WORDS; w++) {
        Uint32 word = first == 0 ? crash_vector[w] : first + w;

        if (vbr[(offset / 4) + w] != word) {
            return FALSE;
        }
    }
    return TRUE;
}

void crash_entry(void)
{
}

void crash_tick_entry(void)
{
}

void syIntBrkRteRte(void)
{
}

/* each interrupt's word before crash_install: syIntBrkRteRte, but where the
 * game holds the code. a word of the game's holds its code plus one */
static Uint32 game_word(Sint32 code)
{
    switch (code) {
    case 0x320: /* Kamui's, at level 6 */
    case 0x360: /* the chains', at level 4 */
    case 0x700: /* the serial port's */
        return (Uint32)code + 1;
    default:
        return (Uint32)syIntBrkRteRte;
    }
}

/* check every interrupt's word: crash_entry where installed is TRUE and the
 * game held none, and game_word's otherwise, but at moved, which holds
 * moved_word */
static void check_interrupts(int installed, Sint32 moved, Uint32 moved_word)
{
    Sint32 code;

    for (code = 0x1c0; code < 0x800; code += 0x20) {
        Uint32 word = USER_VECT(code);

        if (code == 0x1e0) {
            continue; /* the user break's, an exception's */
        }
        if (code == moved) {
            assert(word == moved_word);
        } else if (installed && game_word(code) == (Uint32)syIntBrkRteRte) {
            assert(word == (Uint32)crash_entry);
        } else {
            assert(word == game_word(code));
        }
    }
}

uint32_t crash_scanout(void)
{
    return scanout;
}

void crash_capture_hang(uint32_t elapsed)
{
    last_report = elapsed;
    reports++;
}

void crash_capture_stall(uint32_t seconds, uint32_t frame)
{
    last_stall = seconds;
    last_frame = frame;
    stalls++;
}

/* a tick of timer 1: its underflow sets UNF, and its handler runs */
static void timer_tick(void)
{
    crash_tcr1 |= UNF;
    crash_tick(SYD_INT_EVENT_TUNI1, 0x8c2e7e88);
    assert(!(crash_tcr1 & UNF) && (crash_tcr1 & UNIE));
}

/* whether timer 1 runs a second a tick, with its interrupt at priority 15 */
static int ticks(void)
{
    return (crash_tstr & STR1) && crash_tcr1 == (SYD_TMR_CLOCK_P1024 | UNIE) &&
           crash_tcor1 == 48827 && crash_tcnt1 == 48827 &&
           crash_ipra == (0x0f00 | OTHER_PRIORITIES) &&
           USER_VECT(SYD_INT_EVENT_TUNI1) == (Uint32)crash_tick_entry;
}

/* the count a timer the screen leaves holds */
#define LEFT_COUNTS 1000
/* the control, count and priority of the game's timer 1, where the game takes
 * the timer from the screen */
#define GAME_TCR1 (SYD_TMR_CLOCK_P64 | UNIE)
#define GAME_COUNTS 2000
#define GAME_PRIORITY 0x0300

/* stop timer 1 with tcr1 in its control register and LEFT_COUNTS in its
 * constant and count, put IPRA's other fields alone in IPRA, and put word in
 * the timer's interrupt's word */
static void stopped_timer(Uint16 tcr1, Uint32 word)
{
    crash_tstr = 0;
    crash_tcr1 = tcr1;
    crash_tcor1 = LEFT_COUNTS;
    crash_tcnt1 = LEFT_COUNTS;
    crash_ipra = OTHER_PRIORITIES;
    USER_VECT(SYD_INT_EVENT_TUNI1) = word;
}

/* whether timer 1 and IPRA hold what stopped_timer gave them, but tstr in
 * TSTR and tcr1 in TCR1, and the timer's interrupt's word holds word */
static int timer_left(Uint8 tstr, Uint16 tcr1, Uint32 word)
{
    return crash_tstr == tstr && crash_tcr1 == tcr1 &&
           crash_tcor1 == LEFT_COUNTS && crash_tcnt1 == LEFT_COUNTS &&
           crash_ipra == OTHER_PRIORITIES &&
           USER_VECT(SYD_INT_EVENT_TUNI1) == word;
}

SYCHAIN syChainAddHandler(SY_CHAIN_EVENT event, void (*handler)(void *),
                          Uint32 priority, void *arg)
{
    assert(interrupt_mask == IMASK_ALL && !vblank);
    assert(event == SYD_CHAIN_EVENT_IML6_VBLANK && priority == 0x7fffffff);
    assert(arg == NULL);
    registrations++;
    if (next_handle) {
        vblank = handler;
    }
    return next_handle;
}

void syChainDeleteHandler(SYCHAIN handle)
{
    assert(interrupt_mask == IMASK_ALL && handle && handle == next_handle);
    assert(vblank);
    vblank = NULL;
}

int main(void)
{
    unsigned int tick;
    unsigned int tick_count;
    Sint32 code;

    fill_vector(0x100, STUB);
    fill_vector(0x400, STUB);
    for (code = 0x1c0; code < 0x800; code += 0x20) {
        if (code != 0x1e0) {
            USER_VECT(code) = game_word(code);
        }
    }
    crash_remove();
    check_interrupts(FALSE, 0, 0);
    assert(!ticks() && crash_ipra == OTHER_PRIORITIES);
    assert(vector_holds(0x100, STUB) && vector_holds(0x400, STUB));
    assert(written_back(0, 0));
    crash_install(); /* A full chain pool still permits exception capture. */
    assert(!vblank && interrupt_mask == 4);
    /* each vector, written back, and the instruction cache invalidated */
    assert(vector_holds(0x100, 0) && vector_holds(0x400, 0));
    assert(written_back(0x100, 0x400));
    /* NMI and each interrupt the game leaves to syIntBrkRteRte, and timer 1's
     * for the ticks */
    check_interrupts(TRUE, SYD_INT_EVENT_TUNI1, (Uint32)crash_tick_entry);
    assert(ticks());
    /* with no vblank watch on the chain, no tick reports a stall */
    for (tick_count = 0; tick_count < 30; tick_count++) {
        timer_tick();
    }
    assert(stalls == 0);
    next_handle = 7;
    crash_install();
    crash_install();
    assert(vblank && registrations == 2 && interrupt_mask == 4);
    assert(written_back(0, 0));

    for (tick = 1; tick <= 1860; tick++) {
        vblank(NULL);
        assert(reports ==
               (unsigned)((tick >= 1800) + (tick >= 1830) + (tick >= 1860)));
    }
    assert(last_report == 1860);
    scanout++;
    vblank(NULL);
    for (tick = 1; tick < 1800; tick++) {
        vblank(NULL);
    }
    assert(reports == 3);
    vblank(NULL);
    assert(reports == 4 && last_report == 1800);

    /* the vblanks above, then ten ticks without one */
    for (tick_count = 1; tick_count <= 12; tick_count++) {
        timer_tick();
        assert(stalls == (tick_count >= 11 ? tick_count - 10 : 0));
    }
    assert(last_stall == 11 && last_frame == 0x8c2e7e88);
    /* a vblank starts the count again */
    vblank(NULL);
    for (tick_count = 1; tick_count <= 10; tick_count++) {
        timer_tick();
    }
    assert(stalls == 2);
    timer_tick();
    assert(stalls == 3 && last_stall == 10);

    crash_remove();
    crash_remove();
    assert(vblank && interrupt_mask == 4 && ticks());
    check_interrupts(TRUE, SYD_INT_EVENT_TUNI1, (Uint32)crash_tick_entry);
    assert(vector_holds(0x100, 0) && vector_holds(0x400, 0));
    assert(written_back(0, 0));
    /* after the install, another copy takes the TLB miss's vector, and the
     * game takes timer 1 as syTmrInt1Set does after syTmrInt1Cancel: the
     * interrupt's word, the control, count and priority, and the start */
    fill_vector(0x400, OTHER_COPY);
    crash_tstr = STR1;
    crash_tcr1 = GAME_TCR1;
    crash_tcor1 = GAME_COUNTS;
    crash_tcnt1 = GAME_COUNTS;
    crash_ipra = GAME_PRIORITY | OTHER_PRIORITIES;
    USER_VECT(0x420) = 0x420 + 1;
    crash_remove();
    crash_remove();
    assert(!vblank && interrupt_mask == 4);
    assert(vector_holds(0x100, STUB) && vector_holds(0x400, OTHER_COPY));
    /* the vector given back alone, written back */
    assert(written_back(0x100, 0));
    /* the game's timer, as the game left it */
    check_interrupts(FALSE, 0x420, 0x420 + 1);
    assert(crash_tstr == STR1 && crash_tcr1 == GAME_TCR1);
    assert(crash_tcor1 == GAME_COUNTS && crash_tcnt1 == GAME_COUNTS);
    assert(crash_ipra == (GAME_PRIORITY | OTHER_PRIORITIES));

    /* another copy of the screen holds timer 1 */
    crash_tcr1 = SYD_TMR_CLOCK_P1024 | UNIE;
    crash_tstr = STR1;
    crash_ipra = 0x0f00 | OTHER_PRIORITIES;
    USER_VECT(SYD_INT_EVENT_TUNI1) = 0x0c0de420;

    next_handle = 0;
    crash_install();
    assert(written_back(0x100, 0x400));
    crash_remove();
    assert(written_back(0x100, 0x400));
    assert(!vblank && registrations == 3 && interrupt_mask == 4);
    assert(vector_holds(0x100, STUB) && vector_holds(0x400, OTHER_COPY));
    /* the other copy's timer, untouched */
    assert(crash_tcr1 == (SYD_TMR_CLOCK_P1024 | UNIE) && crash_tstr == STR1);
    assert(crash_ipra == (0x0f00 | OTHER_PRIORITIES));
    assert(USER_VECT(SYD_INT_EVENT_TUNI1) == 0x0c0de420);

    /* the game's handler, after its one shot: the timer stopped and its
     * interrupt off, but the word still the game's */
    stopped_timer(SYD_TMR_CLOCK_P64, 0x420 + 1);
    crash_install();
    assert(written_back(0x100, 0x400));
    assert(timer_left(0, SYD_TMR_CLOCK_P64, 0x420 + 1));
    crash_remove();
    assert(written_back(0x100, 0x400));
    assert(timer_left(0, SYD_TMR_CLOCK_P64, 0x420 + 1));

    /* a poll of the timer: started, its interrupt off, and the word
     * syIntBrkRteRte, which the install takes as it takes any other */
    stopped_timer(SYD_TMR_CLOCK_P64, (Uint32)syIntBrkRteRte);
    crash_tstr = STR1;
    crash_install();
    assert(written_back(0x100, 0x400));
    assert(timer_left(STR1, SYD_TMR_CLOCK_P64, (Uint32)crash_entry));
    crash_remove();
    assert(written_back(0x100, 0x400));
    assert(timer_left(STR1, SYD_TMR_CLOCK_P64, (Uint32)syIntBrkRteRte));

    /* the boot ROM's TCR1, with UNIE set, but the timer stopped and the word
     * syIntBrkRteRte, as syIntInit leaves it: the screen takes the timer */
    stopped_timer(SYD_TMR_CLOCK_P16 | UNIE, (Uint32)syIntBrkRteRte);
    crash_install();
    assert(written_back(0x100, 0x400));
    assert(ticks());
    /* the removal stops the timer, and gives back timer 1's priority alone:
     * timer 2's, which changes meanwhile, stays */
    crash_ipra = (crash_ipra & ~0x00f0) | 0x0030;
    crash_remove();
    assert(written_back(0x100, 0x400));
    assert(!(crash_tstr & STR1) && crash_tcr1 == 0);
    assert(crash_ipra == ((OTHER_PRIORITIES & ~0x00f0) | 0x0030));
    assert(USER_VECT(SYD_INT_EVENT_TUNI1) == (Uint32)syIntBrkRteRte);
    return 0;
}
