#include <sg_xpt.h>

/* the member exports this datum, though no header of the SDK declares it.
 * njFraction leaves its argument's integral part here */
/* NOLINTBEGIN(misc-use-internal-linkage) */
Float FracInt;
/* NOLINTEND(misc-use-internal-linkage) */

#ifdef DREAMCAST
#include <ninja.h>

#ifdef NONMATCHING
#include <float_bits.h>
#include <mathf.h>

/* Split the value once for both results. Below one, the integer part
 * is signed zero. From 2^23 up every finite float is already integral. */
Float njFraction(Float n)
{
    union float_constant part;
    Uint32 magnitude;
    Uint32 sign;

    part.value = n;
    sign = part.bits & FLOAT_SIGN;
    magnitude = part.bits & ~FLOAT_SIGN;
    if (magnitude < (FLOAT_BIAS << FLOAT_FRACTION_BITS)) {
        part.bits = sign;
        FracInt = part.value;
        return n;
    }
    if (magnitude >= WHOLE_EXPONENT) {
        /* Infinity leaves a signed zero too. Preserve modff's handling
         * of NaNs, including its write to errno. */
        if (magnitude > FLOAT_EXPONENT) {
            return modff(n, &FracInt);
        }
        FracInt = n;
        part.bits = sign;
    } else {
        /* The conversion fits, and a nonzero integer keeps its sign.
         * Put the sign back on a zero remainder under -ffast-math. */
        FracInt = (Float)(Sint32)n;
        part.value = n - FracInt;
        part.bits |= sign;
    }
    return part.value;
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
