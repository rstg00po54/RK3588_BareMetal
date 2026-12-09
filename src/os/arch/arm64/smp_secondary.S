/* Stackless EL3 cold-boot experiment. No primary entry, no peripheral access.
 * Slot ABI: 64 bytes; ready is published only after all payload writes.
 * Each core computes sum(1..1024) + 1024 * Aff1 and parks in WFE. */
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
    dsb sy
    movz w5, #0x5031
    movk w5, #0x534d, lsl #16
    str w5, [x4, #40]
    dsb sy
2:
    wfe
    b 2b
.size smp_secondary_entry, .-smp_secondary_entry
