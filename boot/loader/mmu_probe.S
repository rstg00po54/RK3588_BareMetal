/* Scoped EL3 MMU-only test. No UART/MMIO or cache maintenance while
 * translated. Caller masks exceptions, supplies identity-mapped result
 * storage, scratch and tables; no cache enabled. A synchronous abort
 * can return to cleanup if the temporary vectors remain reachable. */
.section .text.mmu_probe,"ax",%progbits
.balign 4
.global loader_mmu_probe
.type loader_mmu_probe,%function
loader_mmu_probe:
    // x0 table PA, x1 scratch PA, x2 result[6], x3 TCR, x4 MAIR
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
    ldr x16, [x1]
    str x16, [x2,#24]
    mvn x16, x16
    str x16, [x1]
    dsb sy
    mov w0, #1
mmu_probe_cleanup:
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
