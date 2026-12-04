#ifdef DREAMCAST
#include <ninja.h>

#ifdef NONMATCHING
/* this side turns by SH4ZAM, which doesn't keep the console's bits. SH4ZAM
 * turns a matrix in memory inside XMTRX, which holds Ninja's current matrix,
 * and leaves it there. the shipped body turns m and leaves the current matrix
 * alone, so this side keeps XMTRX and loads it back */
#undef njRotateY
/* the turn of m in memory, out of line, so that the path for XMTRX needs no
 * stack frame */
static void __attribute__((noinline, cold)) turn_memory(NJS_MATRIX *m,
                                                        Angle ang)
{
    shz_mat4x4_t keep;

    shz_xmtrx_store_4x4(&keep);
    shz_mat4x4_rotate_y_u16((shz_mat4x4_t *)m, (uint16_t)ang);
    shz_xmtrx_load_4x4(&keep);
}

void njRotateY(NJS_MATRIX *m, Angle ang)
{
    if (m == NULL) {
        shz_xmtrx_rotate_y_u16((uint16_t)ang);
    } else {
        turn_memory(m, ang);
    }
}
#else
/* clang-format off */
/* the turn differs from the unit matrix in rows 0 and 2, made from FSCA's sine
 * and cosine. FTRV multiplies each by XMTRX, and the products replace XMTRX's
 * rows 0 and 2. for m in memory, m's rows 0 and 2 stand in for XMTRX's while
 * the FTRVs run. the products then go back to m. XMTRX's own rows 0 and 2
 * wait in FR8 to FR15. so the caller's FR12 to FR15, which the call keeps,
 * wait on the stack */
/* @asm operand: ftrv-registers, FTRV XMTRX,FV4 at 0x8c119aac multiplies the
 * turn's row for z */
#pragma inline_asm(njRotateY)
void njRotateY(NJS_MATRIX *m, Angle ang)
{
        TST         R4,R4
        BF/S        ?memory
        LDS         R5,FPUL
        FLDI0       FR3
        FSCA        FPUL,DR0
        FLDI0       FR5
        FLDI0       FR7
        FMOV.S      FR0,FR2
        FMOV.S      FR1,FR0
        FLDI0       FR1
        FMOV.S      FR0,FR6
        FMOV.S      FR2,FR4
        FNEG        FR2
        FTRV        XMTRX,FV0
        FTRV        XMTRX,FV4
        FSCHG
        FMOV        DR0,XD0
        FMOV        DR2,XD2
        FMOV        DR4,XD8
        FMOV        DR6,XD10
        RTS
        FSCHG
?memory:
        FLDI0       FR3
        FSCA        FPUL,DR0
        FLDI0       FR5
        FLDI0       FR7
        FMOV.S      FR0,FR2
        FMOV.S      FR1,FR0
        FLDI0       FR1
        FMOV.S      FR0,FR6
        FMOV.S      FR2,FR4
        FNEG        FR2
        FMOV.S      FR12,@-R15
        FMOV.S      FR13,@-R15
        FMOV.S      FR14,@-R15
        FMOV.S      FR15,@-R15
        FSCHG
        FMOV        XD0,DR8
        FMOV        XD2,DR10
        FMOV        XD8,DR12
        FMOV        XD10,DR14
        FSCHG
        FRCHG
        FMOV.S      @R4+,FR0
        FMOV.S      @R4+,FR1
        FMOV.S      @R4+,FR2
        FMOV.S      @R4+,FR3
        ADD         #16,R4
        FMOV.S      @R4+,FR8
        FMOV.S      @R4+,FR9
        FMOV.S      @R4+,FR10
        FMOV.S      @R4+,FR11
        FRCHG
        FTRV        XMTRX,FV0
        FTRV        XMTRX,FV4
        FMOV.S      FR7,@-R4
        FMOV.S      FR6,@-R4
        FMOV.S      FR5,@-R4
        FMOV.S      FR4,@-R4
        ADD         #-16,R4
        FMOV.S      FR3,@-R4
        FMOV.S      FR2,@-R4
        FMOV.S      FR1,@-R4
        FMOV.S      FR0,@-R4
        FSCHG
        FMOV        DR8,XD0
        FMOV        DR10,XD2
        FMOV        DR12,XD8
        FMOV        DR14,XD10
        FSCHG
        FMOV.S      @R15+,FR15
        FMOV.S      @R15+,FR14
        FMOV.S      @R15+,FR13
        RTS
        FMOV.S      @R15+,FR12
}
/* clang-format on */
#endif
#endif
