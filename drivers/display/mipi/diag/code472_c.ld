/* CODE472 raw image starts at offset zero. No runtime data or BSS. */
ENTRY(_start)
SECTIONS {
    . = 0;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(16);
    }
    .data : { *(.data .data.*) *(.got .got.*) }
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
    ASSERT(_start == 0, "CODE472 entry must be at offset zero")
    ASSERT(SIZEOF(.text) <= 65536, "CODE472 exceeds 64KiB")
    ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "unexpected runtime data")
}
