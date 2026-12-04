ENTRY(_start)

SECTIONS {
    . = 0;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    }
    .data : {
        *(.data .data.*)
        *(.got .got.*)
    }
    .bss (NOLOAD) : {
        *(.bss .bss.* COMMON)
    }
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
    ASSERT(_start == 0, "bad app entry")
    ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "ABI1 has no data relocation or BSS init")
    ASSERT(SIZEOF(.text) <= 65536, "app too large")
}
