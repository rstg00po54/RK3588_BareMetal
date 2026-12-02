/* SPDX-License-Identifier: GPL-2.0-only */
ENTRY(_start)
SECTIONS {
  . = LOAD_ADDR;
  .text : { KEEP(*(.text.entry)) *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) }
  .data : { *(.data .data.*) }
  . = ALIGN(16);
  .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(16); __bss_end = .; }
  .stack (NOLOAD) : { . = ALIGN(16); . += 4096; __stack_top = .; }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
  ASSERT((LOAD_ADDR & 0x7ff) == 0, "LOAD_ADDR must be 2KiB aligned")
  ASSERT(__stack_top - LOAD_ADDR <= 0x10000, "payload exceeds reserved 64KiB")
}
