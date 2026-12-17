#include <sg_xpt.h>

/* the member exports this datum, though no header of the SDK declares it.
 * njFraction leaves its argument's integral part here */
/* NOLINTBEGIN(misc-use-internal-linkage) */
Float FracInt;
/* NOLINTEND(misc-use-internal-linkage) */

#ifdef DREAMCAST
#include <ninja.h>

#ifdef NONMATCHING
/* Call the same split directly and preserve both signs of zero. */
#include <mathf.h>

Float njFraction(Float n)
{
    return modff(n, &FracInt);
}
#else
/* clang-format off */
/* @asm open: SHC's dead RTS follows a tail jump, not the body's own return */
#pragma inline_asm(njFraction)
Float njFraction(Float n)
{
        .IMPORT     _modff
        MOV.L       #_modff,R0
        MOV.L       #_FracInt,R4
        JMP         @R0
        NOP
}
/* clang-format on */
#endif
#endif
