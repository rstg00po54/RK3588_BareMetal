/* SRAM-only test entry. No physical MMIO or DDR access. */
.section .text.boot,"ax",%progbits
.global _start
_start:
    msr daifset, #0xf
    mrs x0, CurrentEL
    cmp x0, #12
    b.ne halt
    msr spsel, #1
    adr x0, __stack_top
    mov sp, x0
    adr x0, dry_vectors
    msr vbar_el3, x0
    isb
    adr x0, __bss_start
    adr x1, __bss_end
1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
    bl boot_main
halt:
    wfe
    b halt
fault:
    adr x0, main528_dry_status
    movz w1, #0x00fe
    movk w1, #0x528d, lsl #16
    str w1,[x0]
    b halt
.balign 2048
dry_vectors:
.rept 16
    b fault
    .balign 128
.endr
