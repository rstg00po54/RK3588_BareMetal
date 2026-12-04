/* DDR resident CODE472: loader bounds supplied by shared memory layout. */
ENTRY(_start)

SECTIONS {
    . = __ddr_image_base;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }
    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .srodata .srodata.*)
    }
    .data : ALIGN(8) {
        *(.data .data.* .sdata .sdata.* .got .got.*)
        . = ALIGN(4);
    }
    __image_end = .;
    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(8);
        __bss_end = .;
    }
    __loader_stack_top = __ddr_stack_top;
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(_start == __ddr_image_base, "DDR loader entry")
ASSERT(__image_end - _start <= __ddr_image_max, "DDR loader image span exceeded")
ASSERT(__bss_end <= __ddr_bss_end, "DDR loader BSS overlaps stack")
ASSERT(__ddr_stack_top > __ddr_bss_end, "DDR loader stack layout")
