ENTRY(_start)

SECTIONS {
    . = 0xff001000;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }
    .rodata : {
        *(.rodata .rodata.*)
    }
    .data : {
        *(.data .data.*)
    }
    . = ALIGN(16);
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }
    .stack (NOLOAD) : {
        . = ALIGN(16);
        . += 4096;
        __stack_top = .;
    }
    __image_end = .;
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(_start == 0xff001000, "bad entry")
ASSERT(__image_end <= 0xff006000, "probe overlaps live image")
