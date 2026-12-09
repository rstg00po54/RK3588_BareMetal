/* EL3 secondary entry. No primary entry, no peripheral access.
 * Slot ABI: 64 bytes; ready is published only after all payload writes.
 * Each core validates its entry, then accepts repeated work through a mailbox. */
.section .text.smp_secondary,"ax",%progbits
.balign 16
.global smp_secondary_entry
.type smp_secondary_entry,%function
smp_secondary_entry:
    msr daifset, #0xf
    mrs x0, CurrentEL
    cmp x0, #12
    b.ne 2f
    mrs x1, sctlr_el3
    tbnz x1, #0, 2f
    tbnz x1, #2, 2f
    mrs x2, mpidr_el1
    ubfx x3, x2, #8, #8
    cbz x3, 2f
    cmp x3, #7
    b.hi 2f
    and x4, x2, #0xffffff
    cmp x4, x3, lsl #8
    b.ne 2f
    adrp x4, smp_slots
    add x4, x4, :lo12:smp_slots
    add x4, x4, x3, lsl #6
    mrs x5, midr_el1
    stp x2, x5, [x4]
    lsr x0, x0, #2
    stp x0, x1, [x4, #16]
    mov x5, #0
    mov x6, #1024
1:
    add x5, x5, x6
    add x5, x5, x3
    subs x6, x6, #1
    b.ne 1b
    str x5, [x4, #32]
    /* stack[cpu] + 4096 - 64; 16-byte aligned, private EL3 stack. */
    adrp x7, smp_stacks
    add x7, x7, :lo12:smp_stacks
    add x7, x7, x3, lsl #12
    add x7, x7, #4032
    msr spsel, #1
    mov sp, x7
    dsb sy
    movz w5, #0x5031
    movk w5, #0x534d, lsl #16
    str w5, [x4, #40]
    dsb sy
    b smp_worker_loop
2:
    wfe
    b 2b
.size smp_secondary_entry, .-smp_secondary_entry

/* ID, mailbox and sequence in callee-saved registers.
 * C mode uses the private EL3 stack and AAPCS64 callee-saved registers. */
.type smp_worker_loop,%function
smp_worker_loop:
    mov x20, x3
    adrp x19, smp_work_slots
    add x19, x19, :lo12:smp_work_slots
    add x19, x19, x20, lsl #6
    mov w21, #0
3:
    ldr w22, [x19]
    cmp w22, w21
    b.ne 4f
    wfe
    b 3b
4:
    dsb sy
    ldr w1, [x19, #32]
    mov x0, x20
    isb
    mrs x23, cntpct_el0
    ldr w25, [x19, #36]
    cbz w25, 7f
    cmp w25, #1
    b.eq 9f
    cmp w25, #2
    b.eq 10f
    cmp w25, #3
    b.eq 11f
    cmp w25, #4
    b.eq 12f
    cmp w25, #5
    b.eq 13f
    cmp w25, #6
    b.eq 14f
    cmp w25, #7
    b.eq 15f
    cmp w25, #8
    b.eq 16f
    mov x0, #-1
    b 8f
9:
    bl smp_work_sum_cached
    b 8f
10:
    bl smp_work_c
    b 8f
11:
    bl smp_work_square
    b 8f
12:
    bl smp_work_mmu
    b 8f
13:
    bl smp_work_atomic
    b 8f
14:
    bl smp_work_lock
    b 8f
15:
    bl smp_work_pool
    b 8f
16:
    bl smp_work_gic
    b 8f
7:
    bl smp_work_sum
8:
    isb
    mrs x24, cntpct_el0
    str x0, [x19, #8]
    stp x23, x24, [x19, #16]
    dsb sy
    str w22, [x19, #4]
    dsb sy
    mov w21, w22
    b 3b
.size smp_worker_loop, .-smp_worker_loop

.global smp_work_sum
.type smp_work_sum,%function
smp_work_sum:
    mov x2, #0
    cbz x1, 6f
5:
    add x2, x2, x1
    add x2, x2, x0
    subs x1, x1, #1
    b.ne 5b
6:
    mov x0, x2
    ret
.size smp_work_sum, .-smp_work_sum

/* Temporarily enable only local EL3 instruction caching. Preserve exact
 * original SCTLR; no MMU, DCache, clock, shared memory or peripheral changes.
 * x9/x10 hold SCTLR/LR across the known leaf smp_work_sum (x0-x2 only). */
.global smp_work_sum_cached
.type smp_work_sum_cached,%function
smp_work_sum_cached:
    mrs x9, sctlr_el3
    mov x10, x30
    dsb sy
    ic iallu
    dsb sy
    isb
    orr x11, x9, #0x1000
    msr sctlr_el3, x11
    isb
    bl smp_work_sum
    dsb sy
    msr sctlr_el3, x9
    isb
    ic iallu
    dsb sy
    isb
    mov x30, x10
    ret
.size smp_work_sum_cached, .-smp_work_sum_cached
