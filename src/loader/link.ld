/* 实验：System SRAM 1MiB 内预留 512KiB 代码、256KiB 状态，
 * 末尾 252KiB 不使用。至少 128KiB 镜像并验证远端标记。 */
ENTRY(_start)

MEMORY {
    CODE (rx) : ORIGIN = 0xff001000, LENGTH = 0x80000
    STATE (rw) : ORIGIN = 0xff081000, LENGTH = 0x40000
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
    .probe MAX(ALIGN(__code_end, 4), ORIGIN(CODE) + 0x20000 - 16) : {
        __sram_image_probe = .;
        LONG(0x534c3238);
        LONG(0x13579bdf);
        LONG(0x2468ace0);
        LONG(0x8badf00d);
        __image_end = .;
    } > CODE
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
        . += 0x10000;
        __stack_top = .;
    } > STATE
    __state_end = .;
    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}

ASSERT(_start == ORIGIN(CODE), "bad direct entry")
ASSERT(__image_end <= ORIGIN(CODE) + LENGTH(CODE), "CODE471 large code slot overflow")
ASSERT(__state_end <= ORIGIN(STATE) + LENGTH(STATE), "SRAM state slot overflow")

ASSERT((__vectors_start & 0x7ff) == 0, "VBAR alignment")
