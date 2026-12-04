ENTRY(stage2_entry)

SECTIONS {
    . = 0x02000000;
    .text : {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }
    .rodata : ALIGN(4) {
        *(.rodata .rodata.*)
    }
    .data : ALIGN(4) {
        *(.data .data.*)
    }
    . = ALIGN(4);
    __image_end = .;
    .bss 0x02001000 (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    }
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(stage2_entry == 0x02000000, "bad stage2 entry")
ASSERT(__image_end <= 0x02000200, "stage2 image exceeds 512 bytes")
ASSERT(__bss_end == 0x02001004, "unexpected stage2 BSS")
