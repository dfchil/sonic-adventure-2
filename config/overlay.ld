/* The loader addresses the header and calls its callbacks. It does not
   jump into the header. dc_overlay supplies this image's P0 or P1 base.
   The SH-4 runs overlays from unmapped RAM, so one PT_LOAD segment avoids
   4 KiB page gaps between header, code and data. */
PHDRS
{
  overlay PT_LOAD FLAGS(7);
}
SECTIONS
{
  .head overlay_base : { KEEP(*(.head)) } :overlay
  . = ALIGN(32);
  .text : { *(.text .text.* .gnu.linkonce.t.* P PPOSE PSG) } :overlay
  .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) } :overlay
  . = ALIGN(32);
  .data : { *(.data .data.* .sdata .sdata.* .gnu.linkonce.d.*) } :overlay
  .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* COMMON) } :overlay
  .unexpected : { INPUT_SECTION_FLAGS(SHF_ALLOC) *(*) } :overlay
}
ASSERT(SIZEOF(.unexpected) == 0, "unplaced overlay storage")
