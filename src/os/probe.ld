ENTRY(_start)

SECTIONS {
    . = 0x03001000;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }
    .rodata : {
        *(.rodata .rodata.*)
    }
    .data : {
        *(.data .data.*)
        . = ALIGN(4);
    }
    __image_end = .;
    .bss (NOLOAD) : {
        . = ALIGN(8);
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(8);
        __bss_end = .;
    }
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
    ASSERT(__bss_end < 0x03100000, "eMMC probe image too large")
}
