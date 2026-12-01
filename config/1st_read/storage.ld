/* Retain the input families before the resident relocatable link combines
   them. The SDK cache objects have no ordinary mutable storage. */
SECTIONS
{
    /* The first instructions and the mutable handle share one loader
       record. strt1's ELF text input supplies its execute permission. */
    .resident.head :
    {
        *strt1.o(.text)
        *(DSGLH)
        *(.data.ovg_libhdl)
    }
    .resident.matrix (NOLOAD) : { *(.bss.matrix_stack) }
    .resident.sdk_data32 :
    {
        *1st_read-cache.o(.data .data.* .sdata .sdata.* .gnu.linkonce.d.* .gnu.linkonce.s.*)
    }
    .resident.sdk_bss32 (NOLOAD) :
    {
        *1st_read-cache.o(.bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* .gnu.linkonce.sb.* COMMON)
    }
    .resident.sdk_data :
    {
        *1st_read-sdk.o(.data .data.* .sdata .sdata.* .gnu.linkonce.d.* .gnu.linkonce.s.*)
    }
    .resident.sdk_bss (NOLOAD) :
    {
        *1st_read-sdk.o(.bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* .gnu.linkonce.sb.* COMMON)
    }
    /* The resident network SDK's BSS, which image.ld places past the heap's
       start (PORTS.md#online). Its code and data join the image's own. */
    /* The Ultimate Edition's resident code, which image.ld places in its
       own area (system/areas.h ULTIMATE_AREA), loaded from ULTIMATE.BIN */
    .resident.ultimate_code :
    {
        _ultimate_start = .;
        *1st_read-ultimate.o(.text .text.* .rodata .rodata.* .gnu.linkonce.t.* .gnu.linkonce.r.*)
    }
    .resident.ultimate_data :
    {
        *1st_read-ultimate.o(.data .data.* .sdata .sdata.* .gnu.linkonce.d.* .gnu.linkonce.s.*)
        . = ALIGN(32);
        _ultimate_end = .;
    }
    .resident.ultimate_bss (NOLOAD) :
    {
        _ultimate_bss_start = .;
        *1st_read-ultimate.o(.bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* .gnu.linkonce.sb.* COMMON)
        . = ALIGN(32);
        _ultimate_bss_end = .;
    }
    .resident.net_bss (NOLOAD) :
    {
        _online_net_bss_start = .;
        *1st_read-net.o(.bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* .gnu.linkonce.sb.* COMMON)
        . = ALIGN(32);
        _online_net_bss_end = .;
    }
}
