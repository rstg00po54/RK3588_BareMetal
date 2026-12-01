/* Monitor slot by default; direct CODE471 build supplies base via --defsym. */
ENTRY(_start)
SECTIONS {
    . = DEFINED(ddr528_load_base) ? ddr528_load_base : 0xff011000;
    __image_start = .;
    .text : { KEEP(*(.text.boot)) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) *(.got .got.*) }
    . = ALIGN(16);
    .bss (NOLOAD) : {
        __bss_start = .; *(.bss .bss.* COMMON)
        . = ALIGN(16); __bss_end = .;
    }
    .stack : {
        . = ALIGN(16); . += 4096; __stack_top = .;
        BYTE(0); __image_end = .;
    }
    /DISCARD/ : { *(.comment .note* .eh_frame*) }
}
ASSERT(__image_start == 0xff001000 || __image_start == 0xff011000, "Invalid SRAM slot")
ASSERT(_start == __image_start, "Entry must be first byte")
ASSERT(__image_end - __image_start <= 0x10000, "SRAM slot overflow")
