/* The hardware loads the resident at the start of its library header.
   The first record starts execution and the following handle is writable.
   The loader's decompression workspace begins at 0x8c300000. */
ENTRY(_START_SYS)
PHDRS
{
  header PT_LOAD FLAGS(7);
  code PT_LOAD FLAGS(5);
  data PT_LOAD FLAGS(6);
  net PT_LOAD FLAGS(6);
  ultimate PT_LOAD FLAGS(7);
}
SECTIONS
{
  . = 0x8c010000;
  .resident_header : { KEEP(*(.text.resident_entry)) } :header
  . = ALIGN(4096);
  .text : { *(.text .text.* P PSG) } :code
  .rodata : { *(.rodata .rodata.* C CSG) } :code
  . = ALIGN(4096);
  .data : { *(.data.resident .data.resident_sdk) *(.data .data.*) } :data
  .bss (NOLOAD) : { *(.bss.resident) *(.bss .bss.*) } :data
  /* The resident network SDK's BSS (PORTS.md#online) takes main RAM from
     0x8cc00000, where sbinit.c's heap now starts ONLINE_NET_BYTES later.
     It holds no bytes in the file: the online link clears it */
  .net_bss 0x8cc00000 (NOLOAD) : { *(.resident.net_bss) } :net
  /* The Ultimate Edition's resident code and data (system/areas.h
     ULTIMATE_AREA): not in 1ST_READ.BIN but in ULTIMATE.BIN (dc_publish.py),
     which ultimate_load reads here at boot and whose BSS it clears */
  .ultimate 0x8cc40000 :
  {
    *(.resident.ultimate_code)
    . = ALIGN(32);
    *(.resident.ultimate_data)
  } :ultimate
  .ultimate_bss (NOLOAD) : { *(.resident.ultimate_bss) } :ultimate
  .unexpected : { INPUT_SECTION_FLAGS(SHF_ALLOC) *(*) } :data
}
ASSERT(_START_SYS == ADDR(.resident_header) && SIZEOF(.resident_header) == 128,
       "invalid resident startup header")
ASSERT(SIZEOF(.unexpected) == 0, "unplaced resident storage")
ASSERT(ADDR(.bss) + SIZEOF(.bss) <= 0x8c300000,
       "resident overlaps the loader workspace")
ASSERT(_online_net_bss_end <= 0x8cc40000,
       "the network SDK's BSS overruns its room before the Ultimate area")
ASSERT(_ultimate_bss_end <= 0x8cc80000,
       "the Ultimate area's code, data and BSS overrun it before the heap")
