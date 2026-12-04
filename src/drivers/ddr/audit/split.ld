/* Link-only audit, not permission to use physical SRAM. */
ENTRY(audit)

MEMORY {
    CODE (rx) : ORIGIN = 0xff001000, LENGTH = 0x10000
    STATE (rw) : ORIGIN = 0xff011000, LENGTH = 0x10000
}

SECTIONS {
    .text : {
        *(.text .text.*)
    } > CODE
    .rodata : ALIGN(16) {
        *(.rodata .rodata.*)
    } > CODE
    .data : ALIGN(16) {
        *(.data .data.*)
    } > CODE
    __code_end = .;
    .bss (NOLOAD) : ALIGN(16) {
        *(.bss .bss.* COMMON)
    } > STATE
    .stack (NOLOAD) : ALIGN(16) {
        . += 0x4000;
    } > STATE
    __state_end = .;
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
    ASSERT(__code_end <= ORIGIN(CODE) + LENGTH(CODE), "code slot overflow")
    ASSERT(__state_end <= ORIGIN(STATE) + LENGTH(STATE), "state slot overflow")
}
