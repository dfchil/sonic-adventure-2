/* The hardware loads the resident at the start of its library header.
   The first record starts execution and the following handle is writable.
   The SH-4 runs the resident from unmapped RAM, so one PT_LOAD segment avoids
   4 KiB page gaps on disc and in RAM. The loader's decompression workspace
   begins at 0x8c300000. */
ENTRY(_START_SYS)
PHDRS
{
  resident PT_LOAD FLAGS(7);
}
SECTIONS
{
  . = 0x8c010000;
  .resident_header : { KEEP(*(.text.resident_entry)) } :resident
  . = ALIGN(32);
  .text :
  {
    *(.text.hot .text.hot.*)
    *(.text .text.* .gnu.linkonce.t.* P PSG)
    *(.cold.resident)
  } :resident
  .rodata : { *(.rodata .rodata.* C CSG) } :resident
  . = ALIGN(32);
  .data : { *(.data.resident .data.resident_sdk) *(.data .data.*) } :resident
  . = ALIGN(0x4000);
  .bss (NOLOAD) : { *(.bss.resident) *(.bss .bss.*) } :resident
  /* libgcc's 64-bit divisions, which AICAflow's library calls (dc.mk's
     AICAFLOW), bring their unwind tables, and nothing here unwinds */
  /DISCARD/ : { *(.eh_frame) }
  .unexpected : { INPUT_SECTION_FLAGS(SHF_ALLOC) *(*) } :resident
}
ASSERT(_START_SYS == ADDR(.resident_header) && SIZEOF(.resident_header) == 128,
       "invalid resident startup header")
ASSERT(SIZEOF(.unexpected) == 0, "unplaced resident storage")
ASSERT((__startof_B32 & 0x3fff) == 0x2000,
       "matrix_stack must occupy O-cache sets 256..511")
ASSERT(ADDR(.bss) + SIZEOF(.bss) <= 0x8c300000,
       "resident overlaps the loader workspace")
/* startup clears the BSS up to the end of BSG32, startup.ld's last family */
ASSERT(ADDR(.bss) + SIZEOF(.bss) == __endof_BSG32,
       "resident BSS lies past the startup clear")
