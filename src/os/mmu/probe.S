/* Scoped EL3 MMU/cache probe. No UART/MMIO while translated.
 * x5: 0 original MMU probe, 1 WB benchmark, 2 NC benchmark,
 * 3 shared NC atomic counter, 4 shared WBWA atomic counter.
 * Atomic result[9]=start tick; WB mode result[8]=NC rendezvous base.
 * Only the dedicated test block may be cacheable. The WB path
 * invalidates before C=1, cleans+invalidates before restoring C=0.
 * WB synchronous faults fail-stop: no unsafe dirty-cache recovery. */
.section .text.mmu_probe,"ax",%progbits
.balign 4
.global loader_mmu_probe
.type loader_mmu_probe,%function
loader_mmu_probe:
    // x0 table PA, x1 scratch PA, x2 result[10], x3 TCR, x4 MAIR, x5 mode
    mrs x9, sctlr_el3
    mrs x10, tcr_el3
    mrs x11, mair_el3
    mrs x12, ttbr0_el3
    mrs x13, vbar_el3
    mrs x14, par_el1
    adr x16, mmu_probe_vectors
    msr vbar_el3, x16
    isb
    dsb sy
    msr mair_el3, x4
    msr tcr_el3, x3
    msr ttbr0_el3, x0
    isb
    tlbi alle3
    dsb sy
    isb
    orr x16, x9, #1
    msr sctlr_el3, x16
    isb
    at s1e3r, x1
    isb
    mrs x16, par_el1
    str x16, [x2]
    cmp x5, #3
    b.eq mmu_probe_atomic
    cmp x5, #4
    b.eq mmu_probe_atomic_wb
    movz x17, #0xfeb5, lsl #16
    at s1e3r, x17
    isb
    mrs x16, par_el1
    str x16, [x2,#8]
    movz x17, #0x8000, lsl #16
    at s1e3r, x17
    isb
    mrs x16, par_el1
    str x16, [x2,#16]
    cmp x5, #1
    b.ne 2f
    // 64-byte cache lines verified by caller; invalidate dedicated page.
    mov x15, x1
    mov x17, #64
1:
    dc ivac, x15
    add x15, x15, #64
    subs x17, x17, #1
    b.ne 1b
    dsb sy
    orr x16, x9, #1
    orr x16, x16, #4
    msr sctlr_el3, x16
    isb
2:
    cbz x5, 5f
    // Sample effective attributes only after the requested C state is active.
    mrs x16, sctlr_el3
    str x16, [x2,#64]
    at s1e3r, x1
    isb
    mrs x16, par_el1
    str x16, [x2,#72]
    // 16 passes over the same 4 KiB, sum all 8192 64-bit loads.
    mov x7, #0
    mov x8, #16
    isb
    mrs x6, cntpct_el0
3:
    mov x15, x1
    mov x17, #512
4:
    ldr x16, [x15], #8
    add x7, x7, x16
    subs x17, x17, #1
    b.ne 4b
    subs x8, x8, #1
    b.ne 3b
    dsb sy
    isb
    mrs x16, cntpct_el0
    sub x16, x16, x6
    str x16, [x2,#48]
    str x7, [x2,#56]
5:
    ldr x16, [x1]
    str x16, [x2,#24]
    mvn x16, x16
    str x16, [x1]
    dsb sy
    cmp x5, #1
    b.ne 7f
    mov x15, x1
    mov x17, #64
6:
    dc civac, x15
    add x15, x15, #64
    subs x17, x17, #1
    b.ne 6b
    dsb sy
7:
    mov w0, #1
    b mmu_probe_cleanup

/* WB mode: invalidate only the dedicated counter line before C=1.
 * No core may access the counter until all eight have completed this step.
 * All code, stacks, page tables, DMA buffers and flags remain NC. */
mmu_probe_atomic_wb:
    tbnz x16, #0, mmu_atomic_bad
    dc ivac, x1
    dsb sy
    orr x16, x9, #1
    orr x16, x16, #4
    msr sctlr_el3, x16
    isb
    at s1e3r, x1
    isb
    mrs x16, par_el1
    str x16, [x2]
    tbnz x16, #0, mmu_atomic_bad
    lsr x17, x16, #56
    cmp x17, #0xff
    b.ne mmu_atomic_bad
    ldr x3, [x2,#64]
    mrs x4, mpidr_el1
    ubfx x4, x4, #8, #8
    cmp x4, #7
    b.hi mmu_atomic_bad
    ldr x17, [x2,#72]
    movz x15, #0xb7, lsl #16
    movk x15, #0x1b00
    add x15, x17, x15
    mov x16, #1
    str x16, [x3,x4,lsl #3]
    dsb sy
    mov x6, #0
mmu_atomic_ready:
    ldr x16, [x3,x6,lsl #3]
    cbz x16, mmu_atomic_ready_wait
    add x6, x6, #1
    cmp x6, #8
    b.lo mmu_atomic_ready
    dsb sy
    b mmu_atomic_gate
mmu_atomic_ready_wait:
    isb
    mrs x16, cntpct_el0
    cmp x16, x15
    b.lo mmu_atomic_ready
    b mmu_atomic_bad

/* NC diagnostic path retained, but normal SMP test now uses WB mode.
 * Keep the exclusive pair register-only; count failed store attempts. */
mmu_probe_atomic:
    tbnz x16, #0, mmu_atomic_bad
    lsr x17, x16, #56
    cmp x17, #0x44
    b.ne mmu_atomic_bad
    ldr x17, [x2,#72]
    movz x15, #0xb7, lsl #16
    movk x15, #0x1b00
    add x15, x17, x15
mmu_atomic_gate:
    isb
    mrs x16, cntpct_el0
    cmp x16, x17
    b.lo mmu_atomic_gate
    mov x7, #0
    mov x8, #0
mmu_atomic_loop:
    ldaxr x16, [x1]
    add x16, x16, #1
    stlxr w17, x16, [x1]
    cbz w17, mmu_atomic_success
    add x7, x7, #1
    cmp x7, #16, lsl #12
    b.hs mmu_atomic_fail
    isb
    mrs x16, cntpct_el0
    cmp x16, x15
    b.lo mmu_atomic_loop
    b mmu_atomic_fail
mmu_atomic_success:
    add x8, x8, #1
    cmp x8, #256
    b.lo mmu_atomic_loop
    str x7, [x2,#48]
    str x8, [x2,#56]
    cmp x5, #4
    b.ne mmu_atomic_done
    /* No further counter access after publishing phase 2. Wait for
     * all cores before the first clean/invalidate on the success path. */
    dsb sy
    mov x16, #2
    str x16, [x3,x4,lsl #3]
    dsb sy
    mov x6, #0
mmu_atomic_finish:
    ldr x16, [x3,x6,lsl #3]
    cmp x16, #2
    b.ne mmu_atomic_finish_wait
    add x6, x6, #1
    cmp x6, #8
    b.lo mmu_atomic_finish
    dsb sy
mmu_atomic_done:
    mov w0, #1
    b mmu_probe_cleanup
mmu_atomic_finish_wait:
    isb
    mrs x16, cntpct_el0
    cmp x16, x15
    b.lo mmu_atomic_finish
    b mmu_atomic_fail
mmu_atomic_fail:
    str x7, [x2,#48]
    str x8, [x2,#56]
mmu_atomic_bad:
    clrex
    mov w0, #0
mmu_probe_cleanup:
    cmp x5, #4
    b.ne mmu_probe_restore
    mrs x16, sctlr_el3
    tbz x16, #2, mmu_probe_restore
    /* Only the counter line could be dirty. If maintenance faults,
     * fail-stop rather than turning off C with unknown dirty state. */
    mov x5, #1
    dsb sy
    dc civac, x1
    dsb sy
mmu_probe_restore:
    dsb sy
    msr sctlr_el3, x9
    isb
    tlbi alle3
    dsb sy
    isb
    msr tcr_el3, x10
    msr mair_el3, x11
    msr ttbr0_el3, x12
    msr par_el1, x14
    msr vbar_el3, x13
    isb
    ret
mmu_probe_sync:
    cmp x5, #1
    b.eq mmu_probe_unexpected
    clrex
    mrs x16, esr_el3
    str x16, [x2,#32]
    mrs x16, far_el3
    str x16, [x2,#40]
    adr x16, mmu_probe_cleanup
    msr elr_el3, x16
    mov w0, #0
    eret
mmu_probe_unexpected:
    wfe
    b mmu_probe_unexpected
.size loader_mmu_probe, .-loader_mmu_probe

/* Current EL using SP_EL3 synchronous entry = vector slot 4. */
.balign 2048
mmu_probe_vectors:
.rept 4
    b mmu_probe_unexpected
    .space 124
.endr
    b mmu_probe_sync
    .space 124
.rept 11
    b mmu_probe_unexpected
    .space 124
.endr
