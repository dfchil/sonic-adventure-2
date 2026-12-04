/* the Dreamcast's crash screen: where the game stopped, and why. it draws
 * straight into the frame buffer the screen shows, and calls nothing of
 * Ninja's. of the game's it calls stage_current_id alone, which returns a word
 * of the resident's, and reads game_state and the stage slot's first bytes.
 * crash_report.h gives its lines.
 *
 * every exception draws the screen and stops the game there: an address error,
 * a TLB miss or protection violation, an FPU exception, an FPU instruction with
 * the FPU disabled, TRAPA, an illegal instruction or a user break. the game
 * handles none of them. Shinobi's own handler for each puts back the stopped
 * code's registers and jumps to H'AC000010. what a retail console does there is
 * not established, and it may resume the game. so the screen may stop a game
 * that a retail console runs on. the game raises one of them itself, by
 * ocean_model_tint's trapa(0). it traps where the word after a model's first
 * chunk isn't NJD_CE. port_stop draws the screen for a failure the game names,
 * and stops there too.
 *
 * the screen takes an exception at its vector, where Shinobi's stub would
 * first push onto the stopped code's stack. the CPU enters a vector with SR.BL
 * set, which turns a fault of that push into a reset. so an exception whose R15
 * addresses no memory reaches the screen too.
 *
 * NMI, and each interrupt whose code holds no handler of the game's, draws the
 * screen and stops the game too. Shinobi's handler would return to the code the
 * interrupt stopped. an interrupt whose source still holds it, as each does
 * until its handler clears the source's flag, would then come again at once,
 * and the game would run no further. the interrupts the game takes keep their
 * handlers: Kamui's vblank and render events at level 6, the chains' Maple,
 * GD-ROM and G2 DMA events at level 4, and the timers' and the serial port's
 * where the game takes them.
 *
 * the vblank handler reports an unchanged scanout base after 1,800 callbacks,
 * then every 30 callbacks. the game keeps running. the vblank's chain runs
 * under interrupt mask 6, after Kamui's own handler. so the watch can't sample
 * while the game masks the vblank, or while code at mask 6 or above runs on:
 * an earlier handler of the chain, Kamui's handler, or a handler of a higher
 * level.
 *
 * timer 1, which the game leaves unused, ticks once a second at priority 15,
 * above every interrupt the game takes. ten ticks with no call of the vblank
 * watch between them report a stall, and so does each tick after, until the
 * watch runs again. the report gives the code the tick stopped, which is where
 * the CPU runs while no vblank handler does: in the game, or in a handler that
 * runs under a mask below 15, as the chains do. the game keeps running. no
 * watch sees code that runs with every interrupt masked or with SR.BL set: a
 * master runs each handler under mask 15, and Kamui's own handler keeps it
 * outside the vblank chain. nor does one see the sound CPU: a stream the AICA
 * keeps looping while the SH-4 runs on is no hang of the SH-4's.
 *
 * an interrupt still enters Shinobi's stub, which pushes onto the stopped
 * code's stack under SR.BL, and then its master, which pushes FPUL and FPSCR
 * under SR.BL. so an interrupt that comes while R15 addresses no memory, or
 * while SR.FD is set, resets the console */
#ifndef DC_CRASH_H
#define DC_CRASH_H

#include <sg_xpt.h>

/* make the screen the handler of the exceptions and interrupts above, and
 * watch for a hang from the vblank chain. call it after syHwInit2, whose
 * syChainInit empties every chain. each call needs a crash_remove. with the
 * chain pool full, the vectors still work, and another install retries the
 * watch. an overlay must remove its copy before the slot takes another
 * overlay.
 *
 * each image that links the screen installs its own copy, and the copies of
 * two images nest. the later copy's removal gives back what it replaced: the
 * earlier copy's vectors and handlers. so it comes first, while the earlier
 * image is still loaded. the resident removes its copy only in sbExitSystem,
 * after which the game never runs again: it leaves for the boot ROM by
 * syBtExit, or by ntLDBrowser for the network browser's loader. so
 * MCWARN.PRS's copy may stay installed then */
void crash_install(void);
/* undo one installation. the last removal leaves the vblank chain, and gives
 * back each vector and each interrupt's word this copy of the screen still
 * holds */
void crash_remove(void);

/* draw the screen for a failure the game can't go on from. stop there, with
 * every interrupt masked. what names the failure in a few words, and number is
 * its code. name is what failed, or null */
void port_stop(const char *what, const char *name, Uint32 number)
    __attribute__((noreturn));

#endif
