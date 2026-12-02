/* SPDX-License-Identifier: GPL-2.0-only */
.section .text.entry,"ax"
.global _start
_start:
    msr daifset, #0xf
    mrs x0, CurrentEL
    cbz x0, 9f
    msr spsel, #1
    adr x1, __stack_top
    mov sp, x1
    adr x1, __bss_start
    adr x2, __bss_end
1:  cmp x1, x2
    b.hs 2f
    str xzr, [x1], #8
    b 1b
2:  adr x1, vectors
    cmp x0, #12
    b.eq 3f
    cmp x0, #8
    b.eq 4f
    msr vbar_el1, x1
    b 5f
3:  msr vbar_el3, x1
    b 5f
4:  msr vbar_el2, x1
5:  isb
    bl diag_main
9:  wfe
    b 9b
.balign 2048
vectors:
.rept 16
    b fault
    .space 124
.endr
fault:
    mrs x0, CurrentEL
    cmp x0, #12
    b.eq 3f
    cmp x0, #8
    b.eq 4f
    mrs x1, esr_el1
    mrs x2, elr_el1
    mrs x3, far_el1
    b 5f
3:  mrs x1, esr_el3
    mrs x2, elr_el3
    mrs x3, far_el3
    b 5f
4:  mrs x1, esr_el2
    mrs x2, elr_el2
    mrs x3, far_el2
5:  adr x4, diag_fault
    stp x1, x2, [x4]
    str x3, [x4, #16]
    mov x5, #1
    str x5, [x4, #24]
    dsb sy
6:  wfe
    b 6b
