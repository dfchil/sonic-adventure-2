! the division of 32-bit integers for gcc's code, which gives 0 for a
! divisor of 0, as shc's runtime does. make dc assembles this as it does
! sh4zam's assembly, outside the link-time compile, and archives it alone
!
! gcc emits a call of libgcc's __sdivsi3_i4i or __udivsi3_i4i for a 32-bit
! integer division it doesn't fold or turn into shifts and multiplies. each
! takes the dividend in r4 and the divisor in r5 and returns the quotient in
! r0, and gcc takes a remainder from that quotient as x - x / y * y.
! config/gcc.mk's GCC_WRAPPED names both, and each image's link wraps them by
! ld's --wrap: each of gcc's calls reaches a wrapper here, and a wrapper's
! __real_ name reaches libgcc's routine
!
! for a divisor of 0, libgcc's routines read their table's byte for it,
! -6, and load a word 6 bytes below a table on 4, which is an address
! error on the sh-4. shc's __divls and __divlu give 0, and set errno,
! which no caller reads. a wrapper gives 0 for a divisor of 0, and
! otherwise jumps to libgcc's routine, which returns to gcc's caller. so
! x / 0 gives 0, and x % 0 gives x. gcc's call is no normal call: gcc
! takes it to change r0, r1, t, pr, mach and macl alone, and keeps every
! other register live across it. each wrapper changes r0, r1 and t alone,
! and runs 5 instructions ahead of libgcc's routine

    .section .text.__wrap___sdivsi3_i4i, "ax", %progbits
    .globl ___wrap___sdivsi3_i4i
    .type ___wrap___sdivsi3_i4i, @function
    .align 2
___wrap___sdivsi3_i4i:
    tst       r5, r5
    bt        1f
    mov.l     2f, r1
    jmp       @r1
    nop
1:  rts
    mov       #0, r0
    .align 2
2:  .long     ___real___sdivsi3_i4i
    .size ___wrap___sdivsi3_i4i, . - ___wrap___sdivsi3_i4i

    .section .text.__wrap___udivsi3_i4i, "ax", %progbits
    .globl ___wrap___udivsi3_i4i
    .type ___wrap___udivsi3_i4i, @function
    .align 2
___wrap___udivsi3_i4i:
    tst       r5, r5
    bt        1f
    mov.l     2f, r1
    jmp       @r1
    nop
1:  rts
    mov       #0, r0
    .align 2
2:  .long     ___real___udivsi3_i4i
    .size ___wrap___udivsi3_i4i, . - ___wrap___udivsi3_i4i
