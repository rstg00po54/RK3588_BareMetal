/* Scoped EL3 MMU/cache probe. No UART/MMIO while translated.
 * x5: 0 original MMU probe, 1 WB benchmark, 2 NC benchmark,
 * 3 shared NC atomic counter, 4 shared WBWA atomic counter,
 * 5 WBWA spinlock protecting ordinary counter/owner/complement,
 * 6 WBWA C task pool, using the entire dedicated scratch page.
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
    b.hs mmu_probe_atomic_wb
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
    cmp x5, #6
    b.ne mmu_wb_invalidate_line
    mov x6, x1
    mov x17, #64
mmu_wb_invalidate_page:
    dc ivac, x6
    add x6, x6, #64
    subs x17, x17, #1
    b.ne mmu_wb_invalidate_page
    b mmu_wb_invalidate_done
mmu_wb_invalidate_line:
    dc ivac, x1
mmu_wb_invalidate_done:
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
    cmp x5, #5
    b.eq mmu_lock_loop
    cmp x5, #6
    b.eq mmu_pool_call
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
/* Lock word [0], protected count [8], owner [16], complement [24].
 * All words fit in the existing single 64-byte WBWA cache line.
 * LDAXR/STXR acquire, STLR release. No device access or calls.
 * x7 retry count, x8 successes, x4 core ID, x15 deadline. */
mmu_lock_loop:
    ldaxr x16, [x1]
    cbnz x16, mmu_lock_held
    mov x16, #1
    stxr w17, x16, [x1]
    cbnz w17, mmu_lock_retry
    ldr x16, [x1,#16]
    cbnz x16, mmu_lock_fault
    add x16, x4, #1
    str x16, [x1,#16]
    ldp x16, x17, [x1,#8]   // count, owner
    ldr x6, [x1,#24]
    mvn x0, x16
    cmp x6, x0
    b.ne mmu_lock_fault
    add x16, x16, #1
    str x16, [x1,#8]
    mvn x16, x16
    str x16, [x1,#24]
    ldr x16, [x1,#16]
    cmp x16, x17
    b.ne mmu_lock_fault
    str xzr, [x1,#16]
    stlr xzr, [x1]
    add x8, x8, #1
    cmp x8, #256
    b.lo mmu_lock_loop
    b mmu_atomic_complete
mmu_lock_held:
    clrex
mmu_lock_retry:
    add x7, x7, #1
    cmp x7, #16, lsl #12
    b.hs mmu_atomic_fail
    isb
    mrs x16, cntpct_el0
    cmp x16, x15
    b.lo mmu_lock_loop
    b mmu_atomic_fail
mmu_lock_fault:
    /* Keep the lock held on detected corruption; peers time out and the
     * experiment is poisoned. Never pretend an invalid update succeeded. */
    b mmu_atomic_fail

mmu_atomic_success:
    add x8, x8, #1
    cmp x8, #256
    b.lo mmu_atomic_loop
mmu_atomic_complete:
    str x7, [x2,#48]
    str x8, [x2,#56]
    b mmu_shared_finish

/* Preserve probe state over the AAPCS64 C callback. Its stack and result
 * area are NC. A fault inside arbitrary C cannot safely use the probe's
 * register-based recovery, so install dedicated fail-stop vectors. */
mmu_pool_call:
    sub sp, sp, #112
    stp x1, x2, [sp,#0]
    stp x3, x4, [sp,#16]
    stp x5, x15, [sp,#32]
    stp x9, x10, [sp,#48]
    stp x11, x12, [sp,#64]
    stp x13, x14, [sp,#80]
    str x30, [sp,#96]
    adr x16, mmu_pool_vectors
    msr vbar_el3, x16
    isb
    mov x0, x1
    mov x1, x4
    mov x3, x2
    mov x2, x15
    bl smp_pool_worker
    ldp x1, x2, [sp,#0]
    ldp x3, x4, [sp,#16]
    ldp x5, x15, [sp,#32]
    ldp x9, x10, [sp,#48]
    ldp x11, x12, [sp,#64]
    ldp x13, x14, [sp,#80]
    ldr x30, [sp,#96]
    add sp, sp, #112
    adr x16, mmu_probe_vectors
    msr vbar_el3, x16
    isb
    ldr x7, [x2,#48]
    ldr x8, [x2,#56]
    cbz x0, mmu_atomic_bad
mmu_shared_finish:
    cmp x5, #4
    b.lo mmu_atomic_done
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
    b.lo mmu_probe_restore
    mrs x16, sctlr_el3
    tbz x16, #2, mmu_probe_restore
    /* If maintenance faults, fail-stop rather than disabling C.
     * Mode 6 dirties the scratch page; older modes only its first line. */
    cmp x5, #6
    mov x5, #1
    b.ne mmu_wb_clean_line
    dsb sy
    mov x6, x1
    mov x17, #64
mmu_wb_clean_page:
    dc civac, x6
    add x6, x6, #64
    subs x17, x17, #1
    b.ne mmu_wb_clean_page
    b mmu_wb_clean_done
mmu_wb_clean_line:
    dsb sy
    dc civac, x1
mmu_wb_clean_done:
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

.balign 2048
mmu_pool_vectors:
.rept 16
    b mmu_probe_unexpected
    .space 124
.endr
