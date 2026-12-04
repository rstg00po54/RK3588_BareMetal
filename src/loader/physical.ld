/* Physical candidate: code in first CODE471 slot; zero-init state/stack in
 * second SRAM slot (sparse hardware preflight passed). Keep raw image <=64KiB. */
ENTRY(_start)

MEMORY {
    CODE (rx) : ORIGIN = 0xff001000, LENGTH = 0x10000
    STATE (rw) : ORIGIN = 0xff011000, LENGTH = 0x10000
}

SECTIONS {
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    } > CODE
    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .srodata .srodata.*)
    } > CODE
    .data : ALIGN(16) {
        *(.data .data.* .sdata .sdata.* .got .got.*)
    } > CODE
    __code_end = .;
    .bss (NOLOAD) : ALIGN(16) {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(16);
        __bss_end = .;
    } > STATE
    .vectors (NOLOAD) : ALIGN(2048) {
        __vectors_start = .;
        . += 0x800;
        __vectors_end = .;
    } > STATE
    .stack (NOLOAD) : ALIGN(16) {
        . += 0x4000;
        __stack_top = .;
    } > STATE
    __state_end = .;
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(_start == ORIGIN(CODE), "bad direct entry")
ASSERT(__code_end <= ORIGIN(CODE) + LENGTH(CODE), "CODE471 code slot overflow")
ASSERT(__state_end <= ORIGIN(STATE) + LENGTH(STATE), "SRAM state slot overflow")

ASSERT((__vectors_start & 0x7ff) == 0, "VBAR alignment")
