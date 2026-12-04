/* Experimental resident CODE472 in the unused tail of System SRAM.
 * Preserve the entire large CODE471 CODE/STATE reservations.
 * USB DMA and last 64 KiB are excluded from all linked sections.
 */
ENTRY(_start)

MEMORY {
    IMAGE (rwx) : ORIGIN = 0xff0c1000, LENGTH = 0x16000
    STACK (rw) : ORIGIN = 0xff0d7000, LENGTH = 0x6000
}

SECTIONS {
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    } > IMAGE
    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .srodata .srodata.*)
    } > IMAGE
    .data : ALIGN(8) {
        *(.data .data.* .sdata .sdata.* .got .got.*)
        . = ALIGN(4);
    } > IMAGE
    __image_end = .;
    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(8);
        __bss_end = .;
    } > IMAGE
    .stack (NOLOAD) : ALIGN(16) {
        . += LENGTH(STACK);
        __loader_stack_top = .;
    } > STACK
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(_start == ORIGIN(IMAGE), "CODE472 IRAM entry mismatch")
ASSERT(__image_end - _start <= 0x10000, "CODE472 exceeds 64 KiB transport")
ASSERT(__bss_end <= ORIGIN(IMAGE) + LENGTH(IMAGE), "CODE472 IRAM BSS overflow")
ASSERT(__loader_stack_top == 0xff0dd000, "CODE472 IRAM stack layout")
ASSERT(__loader_stack_top <= 0xff0dd100 - 64, "USB DMA ring guard overlaps stack")
ASSERT(0xff0dd100 + 0x1100 <= 0xff0de400 - 64, "USB small DMA overlaps large buffer guard")
ASSERT(0xff0de400 + 0x10000+64 <= 0xff0f0000, "USB large DMA overlaps reserved tail")
