/* Retain the resident entry head and matrix stack before the resident
   relocatable link assigns startup bounds. */
SECTIONS
{
    /* The first instructions and the mutable handle share one loader
       record. strt1's ELF text input supplies its execute permission, and
       strt1's DSGLH precedes strt1_records's ID regardless of LTO order. */
    .resident.head :
    {
        *strt1.o(.text)
        *strt1.o(DSGLH)
        *(DSGLH)
        *(.resident.libhdl .data.ovg_libhdl)
    }
    .resident.matrix (NOLOAD) :
    {
        *(.bss.matrix_stack .bss.matrix_stack.*)
    }
}
