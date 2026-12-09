! ADX's decoders for sdk/sofdec/adx_dcd3.c's port, which give the samples
! and the predictor state that ADX_DecodeSteFloat and ADX_DecodeMonoFloat's
! C gives, bit for bit, in about 40% of the C's time. make dc assembles this
! outside the link-time compile, into DC_GAS_LIB with engine/dc/divide.s
!
! the C's sum for each sample is c0 * newer + c1 * older + scale * step, in
! floats of samples shifted up by 16 bits, and gcc's code for it under
! -ffast-math is a fmul, then two fmacs: x = scale * step, x += newer * c0,
! x += c1 * older. the sh-4's fmac rounds once, where a fmul and a fadd
! would round twice, so the code here takes the same three steps in the
! same order. ftrc then truncates the sum to an integer, whose high
! halfword is the sample
!
! the sum of a sample waits on its two predecessors, and the sh-4 takes 3
! cycles for each fmac's result, so a channel alone gives 6 cycles a
! sample at best. the C waits too on the table's loads, the halfword
! stores and its loop. the stereo code here decodes a block of each
! channel at once, so the two chains overlap, reads one table entry of 8
! bytes for both codes of a byte, and writes 2 samples in a longword. its
! order of instructions comes from a list scheduler over the sh-4's
! latencies, as measured on the console
!
! each routine follows gcc's calling convention and saves the registers
! that convention has it save. no routine here checks a block's header for
! the end of the data: the C caller stops each before such a block

! the steps of a code byte's two codes, high nibble then low, as floats of
! samples shifted up by 16 bits, for the bytes -128 to 127 in order, which
! adx_dcd3.c's port writes before its first decoding. a routine indexes the
! table from its middle with the signed byte times 8
    .section .bss.adx_decode_pairs, "aw", %nobits
    .globl _adx_decode_pairs
    .type _adx_decode_pairs, @object
    .align 3
_adx_decode_pairs:
    .space 2048
    .size _adx_decode_pairs, . - _adx_decode_pairs

! void adx_decode_ste(const Sint8 *in, Sint32 npairs, Sint16 *outl,
!                     Sint16 *outr, float st[6])
! decodes npairs pairs of 18-byte blocks, left then right, from in, to outl
! and outr. st holds the left channel's newer and older sums, the right
! channel's, then c0 and c1, and takes the sums back. outl and outr must
! each start on a cache line of 32 bytes: movca.l takes each line of output
! into the cache without reading it from memory, as the whole line gets
! written. pref reads the next pair's input ahead
    .section .text.adx_decode_ste, "ax", %progbits
    .globl _adx_decode_ste
    .type _adx_decode_ste, @function
    .align 5
_adx_decode_ste:
    mov.l   @r15,r1
    mov.l   r8,@-r15
    mov.l   r9,@-r15
    mov.l   r10,@-r15
    mov.l   r11,@-r15
    mov.l   r12,@-r15
    mov.l   r13,@-r15
    mov.l   r14,@-r15
    fmov.s  fr14,@-r15
    fmov.s  fr15,@-r15
    mov.l   r1,@-r15
    mov.l   r5,@-r15
    fmov.s  @r1+,fr7
    fmov.s  @r1+,fr6
    fmov.s  @r1+,fr11
    fmov.s  @r1+,fr10
    fmov.s  @r1+,fr2
    fmov.s  @r1,fr14
    mov.l   .Lmid_adx_decode_ste,r8
    mov     #3,r9
    mov.w   .Lmask_adx_decode_ste,r5
    mov.l   @r15,r0
    tst     r0,r0
    bf      .Lstart_adx_decode_ste
    bra     .Ldone_adx_decode_ste
    nop
    .align 2
.Lmid_adx_decode_ste:
    .long   _adx_decode_pairs+1024
.Lmask_adx_decode_ste:
    .word   0x1fff
    .align 5
.Lstart_adx_decode_ste:
.Lpair_adx_decode_ste:
    mov.w @r4,r0
    mov r4,r1
    add #2,r1
    mov r4,r2
    add #20,r2
    fmov fr2,fr0
    swap.b r0,r0
    mov.b @r2+,r3
    and r5,r0
    add #1,r0
    lds r0,fpul
    shld r9,r3
    mov.w @(18,r4),r0
    float fpul,fr3
    add r8,r3
    fmov.s @r3+,fr8
    swap.b r0,r0
    and r5,r0
    add #1,r0
    fmov.s @r3,fr9
    lds r0,fpul
    mov r4,r0
    float fpul,fr15
    add #36,r0
    pref @r0
    add #32,r0
    fmul fr15,fr8
    pref @r0
    fmul fr15,fr9
    mov.b @r1+,r0
    fmac fr0,fr11,fr8
    shld r9,r0
    mov.b @r1+,r10
    add r8,r0
    fmov.s @r0+,fr4
    shld r9,r10
    mov.b @r1+,r3
    add r8,r10
    fmul fr3,fr4
    fmov.s @r0,fr5
    shld r9,r3
    add r8,r3
    fmac fr0,fr7,fr4
    fmov fr14,fr0
    fmul fr3,fr5
    fmac fr0,fr10,fr8
    fmac fr0,fr6,fr4
    fmov fr2,fr0
    fmac fr0,fr8,fr9
    fmov.s @r10+,fr6
    fmac fr0,fr4,fr5
    fmov fr14,fr0
    ftrc fr4,fpul
    fmac fr0,fr11,fr9
    sts fpul,r11
    fmac fr0,fr7,fr5
    fmul fr3,fr6
    fmov fr2,fr0
    fmov.s @r10,fr7
    ftrc fr5,fpul
    sts fpul,r12
    fmac fr0,fr5,fr6
    ftrc fr8,fpul
    sts fpul,r13
    fmul fr3,fr7
    ftrc fr9,fpul
    sts fpul,r14
    swap.w r12,r12
    xtrct r12,r11
    mov r11,r0
    movca.l r0,@r6
    swap.w r14,r14
    xtrct r14,r13
    mov r13,r0
    movca.l r0,@r7
    mov.b @r2+,r0
    shld r9,r0
    mov.b @r2+,r10
    add r8,r0
    fmov.s @r0+,fr10
    shld r9,r10
    add r8,r10
    fmul fr15,fr10
    fmov.s @r0,fr11
    mov.b @r1+,r0
    fmac fr0,fr9,fr10
    fmov fr14,fr0
    fmul fr15,fr11
    fmac fr0,fr4,fr6
    shld r9,r0
    fmac fr0,fr8,fr10
    fmov.s @r3+,fr4
    fmov fr2,fr0
    add r8,r0
    fmac fr0,fr6,fr7
    fmov.s @r10+,fr8
    fmac fr0,fr10,fr11
    fmov fr14,fr0
    fmul fr3,fr4
    fmac fr0,fr5,fr7
    fmac fr0,fr9,fr11
    fmov.s @r3,fr5
    fmul fr15,fr8
    fmov fr2,fr0
    fmac fr0,fr7,fr4
    fmov.s @r10,fr9
    fmul fr3,fr5
    mov.b @r2+,r3
    fmac fr0,fr11,fr8
    mov.b @r1+,r10
    fmov fr14,fr0
    fmul fr15,fr9
    fmac fr0,fr6,fr4
    shld r9,r3
    fmac fr0,fr10,fr8
    add r8,r3
    fmov fr2,fr0
    ftrc fr6,fpul
    fmac fr0,fr4,fr5
    fmov.s @r0+,fr6
    sts fpul,r11
    fmac fr0,fr8,fr9
    ftrc fr7,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr7,fr5
    ftrc fr10,fpul
    fmov.s @r0,fr7
    fmov.s @r3+,fr10
    fmul fr3,fr6
    fmac fr0,fr11,fr9
    sts fpul,r13
    fmov fr2,fr0
    ftrc fr11,fpul
    fmul fr15,fr10
    fmov.s @r3,fr11
    fmac fr0,fr5,fr6
    mov.b @r2+,r0
    fmul fr3,fr7
    shld r9,r10
    fmac fr0,fr9,fr10
    swap.w r12,r12
    fmov fr14,fr0
    fmul fr15,fr11
    fmac fr0,fr4,fr6
    add r8,r10
    fmac fr0,fr8,fr10
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r0
    sts fpul,r14
    fmac fr0,fr6,fr7
    ftrc fr4,fpul
    mov.l r11,@(4,r6)
    fmov.s @r10+,fr4
    add r8,r0
    sts fpul,r11
    fmac fr0,fr10,fr11
    ftrc fr5,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr5,fr7
    ftrc fr8,fpul
    swap.w r14,r14
    fmov.s @r0+,fr8
    fmul fr3,fr4
    fmac fr0,fr9,fr11
    fmov.s @r10,fr5
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr8
    mov.b @r1+,r3
    fmac fr0,fr7,fr4
    mov.l r13,@(4,r7)
    sts fpul,r13
    fmul fr3,fr5
    ftrc fr9,fpul
    mov.b @r2+,r10
    fmov.s @r0,fr9
    fmac fr0,fr11,fr8
    fmov fr14,fr0
    shld r9,r3
    fmac fr0,fr6,fr4
    swap.w r12,r12
    fmul fr15,fr9
    add r8,r3
    fmac fr0,fr10,fr8
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r10
    sts fpul,r14
    fmac fr0,fr4,fr5
    ftrc fr6,fpul
    mov.l r11,@(8,r6)
    fmov.s @r3+,fr6
    add r8,r10
    sts fpul,r11
    fmac fr0,fr8,fr9
    ftrc fr7,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr7,fr5
    ftrc fr10,fpul
    swap.w r14,r14
    fmov.s @r10+,fr10
    fmul fr3,fr6
    fmac fr0,fr11,fr9
    fmov.s @r3,fr7
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr10
    mov.b @r1+,r0
    fmac fr0,fr5,fr6
    mov.l r13,@(8,r7)
    sts fpul,r13
    fmul fr3,fr7
    ftrc fr11,fpul
    mov.b @r2+,r3
    fmov.s @r10,fr11
    fmac fr0,fr9,fr10
    fmov fr14,fr0
    shld r9,r0
    fmac fr0,fr4,fr6
    swap.w r12,r12
    fmul fr15,fr11
    add r8,r0
    fmac fr0,fr8,fr10
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r3
    sts fpul,r14
    fmac fr0,fr6,fr7
    ftrc fr4,fpul
    mov.l r11,@(12,r6)
    fmov.s @r0+,fr4
    add r8,r3
    sts fpul,r11
    fmac fr0,fr10,fr11
    ftrc fr5,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr5,fr7
    ftrc fr8,fpul
    swap.w r14,r14
    fmov.s @r3+,fr8
    fmul fr3,fr4
    fmac fr0,fr9,fr11
    fmov.s @r0,fr5
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr8
    mov.b @r1+,r10
    fmac fr0,fr7,fr4
    mov.l r13,@(12,r7)
    sts fpul,r13
    fmul fr3,fr5
    ftrc fr9,fpul
    mov.b @r2+,r0
    fmov.s @r3,fr9
    fmac fr0,fr11,fr8
    fmov fr14,fr0
    shld r9,r10
    fmac fr0,fr6,fr4
    swap.w r12,r12
    fmul fr15,fr9
    add r8,r10
    fmac fr0,fr10,fr8
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r0
    sts fpul,r14
    fmac fr0,fr4,fr5
    ftrc fr6,fpul
    mov.l r11,@(16,r6)
    fmov.s @r10+,fr6
    add r8,r0
    sts fpul,r11
    fmac fr0,fr8,fr9
    ftrc fr7,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr7,fr5
    ftrc fr10,fpul
    swap.w r14,r14
    fmov.s @r0+,fr10
    fmul fr3,fr6
    fmac fr0,fr11,fr9
    fmov.s @r10,fr7
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr10
    mov.b @r1+,r3
    fmac fr0,fr5,fr6
    mov.l r13,@(16,r7)
    sts fpul,r13
    fmul fr3,fr7
    ftrc fr11,fpul
    mov.b @r2+,r10
    fmov.s @r0,fr11
    fmac fr0,fr9,fr10
    fmov fr14,fr0
    shld r9,r3
    fmac fr0,fr4,fr6
    swap.w r12,r12
    fmul fr15,fr11
    add r8,r3
    fmac fr0,fr8,fr10
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r10
    sts fpul,r14
    fmac fr0,fr6,fr7
    ftrc fr4,fpul
    mov.l r11,@(20,r6)
    fmov.s @r3+,fr4
    add r8,r10
    sts fpul,r11
    fmac fr0,fr10,fr11
    ftrc fr5,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr5,fr7
    ftrc fr8,fpul
    swap.w r14,r14
    fmov.s @r10+,fr8
    fmul fr3,fr4
    xtrct r14,r13
    fmac fr0,fr9,fr11
    fmov fr2,fr0
    swap.w r12,r12
    fmul fr15,fr8
    mov.l r13,@(20,r7)
    sts fpul,r13
    fmac fr0,fr7,fr4
    ftrc fr9,fpul
    fmov.s @r3,fr5
    sts fpul,r14
    fmac fr0,fr11,fr8
    fmov.s @r10,fr9
    xtrct r12,r11
    fmov fr14,fr0
    fmul fr3,fr5
    fmac fr0,fr6,fr4
    mov.l r11,@(24,r6)
    ftrc fr6,fpul
    swap.w r14,r14
    sts fpul,r11
    fmul fr15,fr9
    ftrc fr7,fpul
    xtrct r14,r13
    fmac fr0,fr10,fr8
    sts fpul,r12
    fmov fr2,fr0
    ftrc fr10,fpul
    fmac fr0,fr4,fr5
    mov.l r13,@(24,r7)
    sts fpul,r13
    fmac fr0,fr8,fr9
    ftrc fr11,fpul
    fmov fr14,fr0
    sts fpul,r14
    fmac fr0,fr7,fr5
    swap.w r12,r12
    fmac fr0,fr11,fr9
    xtrct r12,r11
    ftrc fr4,fpul
    mov.l r11,@(28,r6)
    swap.w r14,r14
    sts fpul,r11
    ftrc fr5,fpul
    xtrct r14,r13
    sts fpul,r12
    add #32,r6
    ftrc fr8,fpul
    mov.l r13,@(28,r7)
    sts fpul,r13
    add #32,r7
    ftrc fr9,fpul
    mov.b @r2+,r3
    sts fpul,r14
    swap.w r12,r12
    xtrct r12,r11
    fmov fr2,fr0
    mov r11,r0
    shld r9,r3
    movca.l r0,@r6
    add r8,r3
    swap.w r14,r14
    fmov.s @r3+,fr10
    xtrct r14,r13
    mov r13,r0
    movca.l r0,@r7
    fmul fr15,fr10
    mov.b @r1+,r0
    fmov.s @r3,fr11
    fmac fr0,fr9,fr10
    shld r9,r0
    mov.b @r1+,r10
    add r8,r0
    fmul fr15,fr11
    fmov.s @r0+,fr6
    shld r9,r10
    mov.b @r1+,r3
    add r8,r10
    fmul fr3,fr6
    fmov.s @r0,fr7
    mov.b @r2+,r0
    shld r9,r3
    add r8,r3
    fmac fr0,fr5,fr6
    fmov fr14,fr0
    fmul fr3,fr7
    fmac fr0,fr8,fr10
    shld r9,r0
    fmac fr0,fr4,fr6
    add r8,r0
    fmov fr2,fr0
    fmov.s @r10+,fr4
    fmac fr0,fr10,fr11
    fmac fr0,fr6,fr7
    fmov.s @r0+,fr8
    fmov fr14,fr0
    ftrc fr6,fpul
    fmul fr3,fr4
    sts fpul,r11
    fmac fr0,fr5,fr7
    fmac fr0,fr9,fr11
    fmov.s @r10,fr5
    fmul fr15,fr8
    fmov fr2,fr0
    fmac fr0,fr7,fr4
    fmov.s @r0,fr9
    fmul fr3,fr5
    mov.b @r2+,r10
    fmac fr0,fr11,fr8
    mov.b @r1+,r0
    fmov fr14,fr0
    fmul fr15,fr9
    fmac fr0,fr6,fr4
    shld r9,r10
    fmac fr0,fr10,fr8
    fmov.s @r3+,fr6
    fmov fr2,fr0
    ftrc fr7,fpul
    fmac fr0,fr4,fr5
    add r8,r10
    sts fpul,r12
    fmac fr0,fr8,fr9
    ftrc fr10,fpul
    fmov fr14,fr0
    fmov.s @r10+,fr10
    fmac fr0,fr7,fr5
    fmul fr3,fr6
    fmov.s @r3,fr7
    fmac fr0,fr11,fr9
    sts fpul,r13
    fmul fr15,fr10
    fmov fr2,fr0
    fmac fr0,fr5,fr6
    mov.b @r2+,r3
    ftrc fr11,fpul
    shld r9,r0
    fmov.s @r10,fr11
    fmac fr0,fr9,fr10
    fmov fr14,fr0
    fmul fr3,fr7
    fmac fr0,fr4,fr6
    swap.w r12,r12
    fmul fr15,fr11
    add r8,r0
    fmac fr0,fr8,fr10
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r3
    sts fpul,r14
    fmac fr0,fr6,fr7
    ftrc fr4,fpul
    mov.l r11,@(4,r6)
    fmov.s @r0+,fr4
    add r8,r3
    sts fpul,r11
    fmac fr0,fr10,fr11
    ftrc fr5,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr5,fr7
    ftrc fr8,fpul
    swap.w r14,r14
    fmov.s @r3+,fr8
    fmul fr3,fr4
    fmac fr0,fr9,fr11
    fmov.s @r0,fr5
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr8
    mov.b @r1+,r10
    fmac fr0,fr7,fr4
    mov.l r13,@(4,r7)
    sts fpul,r13
    fmul fr3,fr5
    ftrc fr9,fpul
    mov.b @r2+,r0
    fmov.s @r3,fr9
    fmac fr0,fr11,fr8
    fmov fr14,fr0
    shld r9,r10
    fmac fr0,fr6,fr4
    swap.w r12,r12
    fmul fr15,fr9
    add r8,r10
    fmac fr0,fr10,fr8
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r0
    sts fpul,r14
    fmac fr0,fr4,fr5
    ftrc fr6,fpul
    mov.l r11,@(8,r6)
    fmov.s @r10+,fr6
    add r8,r0
    sts fpul,r11
    fmac fr0,fr8,fr9
    ftrc fr7,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr7,fr5
    ftrc fr10,fpul
    swap.w r14,r14
    fmov.s @r0+,fr10
    fmul fr3,fr6
    fmac fr0,fr11,fr9
    fmov.s @r10,fr7
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr10
    mov.b @r1+,r3
    fmac fr0,fr5,fr6
    mov.l r13,@(8,r7)
    sts fpul,r13
    fmul fr3,fr7
    ftrc fr11,fpul
    mov.b @r2+,r10
    fmov.s @r0,fr11
    fmac fr0,fr9,fr10
    fmov fr14,fr0
    shld r9,r3
    fmac fr0,fr4,fr6
    swap.w r12,r12
    fmul fr15,fr11
    add r8,r3
    fmac fr0,fr8,fr10
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r10
    sts fpul,r14
    fmac fr0,fr6,fr7
    ftrc fr4,fpul
    mov.l r11,@(12,r6)
    fmov.s @r3+,fr4
    add r8,r10
    sts fpul,r11
    fmac fr0,fr10,fr11
    ftrc fr5,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr5,fr7
    ftrc fr8,fpul
    swap.w r14,r14
    fmov.s @r10+,fr8
    fmul fr3,fr4
    fmac fr0,fr9,fr11
    fmov.s @r3,fr5
    fmov fr2,fr0
    xtrct r14,r13
    fmul fr15,fr8
    mov.b @r1+,r0
    fmac fr0,fr7,fr4
    mov.l r13,@(12,r7)
    sts fpul,r13
    fmul fr3,fr5
    ftrc fr9,fpul
    mov.b @r2+,r3
    fmov.s @r10,fr9
    fmac fr0,fr11,fr8
    fmov fr14,fr0
    shld r9,r0
    fmac fr0,fr6,fr4
    swap.w r12,r12
    fmul fr15,fr9
    add r8,r0
    fmac fr0,fr10,fr8
    xtrct r12,r11
    fmov fr2,fr0
    shld r9,r3
    sts fpul,r14
    fmac fr0,fr4,fr5
    ftrc fr6,fpul
    mov.l r11,@(16,r6)
    fmov.s @r0+,fr6
    add r8,r3
    sts fpul,r11
    fmac fr0,fr8,fr9
    ftrc fr7,fpul
    fmov fr14,fr0
    sts fpul,r12
    fmac fr0,fr7,fr5
    ftrc fr10,fpul
    swap.w r14,r14
    fmov.s @r3+,fr10
    fmul fr3,fr6
    xtrct r14,r13
    fmac fr0,fr11,fr9
    fmov fr2,fr0
    swap.w r12,r12
    fmul fr15,fr10
    mov.l r13,@(16,r7)
    sts fpul,r13
    fmac fr0,fr5,fr6
    ftrc fr11,fpul
    fmov.s @r0,fr7
    sts fpul,r14
    fmac fr0,fr9,fr10
    fmov.s @r3,fr11
    xtrct r12,r11
    fmov fr14,fr0
    fmul fr3,fr7
    fmac fr0,fr4,fr6
    mov.l r11,@(20,r6)
    ftrc fr4,fpul
    swap.w r14,r14
    sts fpul,r11
    fmul fr15,fr11
    ftrc fr5,fpul
    xtrct r14,r13
    fmac fr0,fr8,fr10
    sts fpul,r12
    fmov fr2,fr0
    ftrc fr8,fpul
    fmac fr0,fr6,fr7
    mov.l r13,@(20,r7)
    sts fpul,r13
    fmac fr0,fr10,fr11
    ftrc fr9,fpul
    fmov fr14,fr0
    sts fpul,r14
    fmac fr0,fr5,fr7
    swap.w r12,r12
    fmac fr0,fr9,fr11
    xtrct r12,r11
    ftrc fr6,fpul
    mov.l r11,@(24,r6)
    swap.w r14,r14
    sts fpul,r11
    ftrc fr7,fpul
    xtrct r14,r13
    sts fpul,r12
    ftrc fr10,fpul
    mov.l r13,@(24,r7)
    sts fpul,r13
    ftrc fr11,fpul
    sts fpul,r14
    swap.w r12,r12
    xtrct r12,r11
    mov.l r11,@(28,r6)
    swap.w r14,r14
    xtrct r14,r13
    mov.l r13,@(28,r7)
    add     #32,r6
    add     #32,r7
    mov.l   @r15,r0
    add     #36,r4
    dt      r0
    bt/s    .Ldone_adx_decode_ste
    mov.l   r0,@r15
    bra     .Lpair_adx_decode_ste
    nop
.Ldone_adx_decode_ste:
    add     #4,r15
    mov.l   @r15+,r1
    fmov.s  fr7,@r1
    add     #4,r1
    fmov.s  fr6,@r1
    add     #4,r1
    fmov.s  fr11,@r1
    add     #4,r1
    fmov.s  fr10,@r1
    fmov.s  @r15+,fr15
    fmov.s  @r15+,fr14
    mov.l   @r15+,r14
    mov.l   @r15+,r13
    mov.l   @r15+,r12
    mov.l   @r15+,r11
    mov.l   @r15+,r10
    mov.l   @r15+,r9
    rts
    mov.l   @r15+,r8
    .size _adx_decode_ste, . - _adx_decode_ste

! void adx_decode_mono(const Sint8 *in, Sint32 nblk, Sint16 *out,
!                      float st[4], Sint32 stride)
! decodes nblk blocks of one channel, stride bytes apart, 18 for mono and
! 36 for one channel of stereo, to out, which must start on a longword. st
! holds the newer and older sums, then c0 and c1, and takes the sums back.
! the loop runs with fpscr's sz set, so a fmov moves 8 bytes: one load
! takes both codes' steps
    .section .text.adx_decode_mono, "ax", %progbits
    .globl _adx_decode_mono
    .type _adx_decode_mono, @function
    .align 5
_adx_decode_mono:
    mov.l   @r15,r2         ! stride
    mov.l   r8,@-r15
    mov.l   r9,@-r15
    mov.l   r10,@-r15
    mov.l   r11,@-r15
    mov.l   r12,@-r15
    mov.l   r13,@-r15
    mov.l   r14,@-r15
    fmov.s  fr14,@-r15
    fmov.s  fr15,@-r15
    mov     r7,r1
    fmov.s  @r1+,fr7        ! newer
    fmov.s  @r1+,fr6        ! older
    fmov.s  @r1+,fr2        ! c0
    fmov.s  @r1,fr14        ! c1
    mov.l   .Lmono_mid,r8
    mov     #3,r9
    mov.w   .Lmono_mask,r10
    mov     r2,r12          ! stride
    tst     r5,r5
    bt      .Lmono_done
    fschg
.Lmono_blk:
    mov.w   @r4,r0
    swap.b  r0,r0
    and     r10,r0
    add     #1,r0
    lds     r0,fpul
    float   fpul,fr3
    mov     r4,r1
    add     #2,r1
    mov     #8,r3
.Lmono_loop:
    mov.b   @r1+,r0
    shld    r9,r0
    fmov    @(r0,r8),dr4
    mov.b   @r1+,r0
    shld    r9,r0
    fmov    @(r0,r8),dr10   ! C, D codes staged in dr10
    fmul    fr3,fr4
    fmov    dr2,dr0
    fmul    fr3,fr5
    fmac    fr0,fr7,fr4     ! A += c0 * newer
    fmov    dr14,dr0
    fmul    fr3,fr10
    fmac    fr0,fr6,fr4     ! A += c1 * older
    fmov    dr2,dr0
    fmul    fr3,fr11
    fmac    fr0,fr4,fr5     ! B += c0 * A
    fmov    dr14,dr0
    ftrc    fr4,fpul
    fmac    fr0,fr7,fr5     ! B += c1 * newer
    sts     fpul,r11
    fmov    dr10,dr6        ! C, D accumulators take q*s
    fmov    dr2,dr0
    fmac    fr0,fr5,fr6     ! C += c0 * B
    ftrc    fr5,fpul
    fmov    dr14,dr0
    sts     fpul,r13
    fmac    fr0,fr4,fr6     ! C += c1 * A
    swap.w  r13,r13
    fmov    dr2,dr0
    xtrct   r13,r11
    mov.l   r11,@r6
    fmac    fr0,fr6,fr7     ! D += c0 * C
    fmov    dr14,dr0
    ftrc    fr6,fpul
    fmac    fr0,fr5,fr7     ! D += c1 * B
    sts     fpul,r11
    ftrc    fr7,fpul
    sts     fpul,r13
    swap.w  r13,r13
    xtrct   r13,r11
    mov.l   r11,@(4,r6)
    dt      r3
    bf/s    .Lmono_loop
    add     #8,r6
    dt      r5
    bf/s    .Lmono_blk
    add     r12,r4
    fschg
.Lmono_done:
    fmov.s  fr7,@r7
    add     #4,r7
    fmov.s  fr6,@r7
    fmov.s  @r15+,fr15
    fmov.s  @r15+,fr14
    mov.l   @r15+,r14
    mov.l   @r15+,r13
    mov.l   @r15+,r12
    mov.l   @r15+,r11
    mov.l   @r15+,r10
    mov.l   @r15+,r9
    rts
    mov.l   @r15+,r8
.Lmono_mask:
    .word   0x1fff
    .align 2
.Lmono_mid:
    .long   _adx_decode_pairs+1024
    .size _adx_decode_mono, . - _adx_decode_mono
