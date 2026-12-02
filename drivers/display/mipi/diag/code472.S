/* SPDX-License-Identifier: GPL-2.0-only */
/* RK3588 CODE472 diagnostic: stackless, position independent, UART2 inherited. */
.section .text.boot,"ax",%progbits
.global _start
_start:
#ifdef MIPI_DDR_APP
    /* DAP1 ABI: 独立 MIPI 应用，保留调用者寄存器及返回地址。 */
    .long 0x31504144, 1, 16, 1
    sub sp, sp, #112
    stp x18, x19, [sp, #0]
    stp x20, x21, [sp, #16]
    stp x22, x23, [sp, #32]
    stp x24, x25, [sp, #48]
    stp x26, x27, [sp, #64]
    stp x28, x29, [sp, #80]
    str x30, [sp, #96]
    mov w0, #1
    str w0, [sp, #104] /* default failure until complete display */
#endif
    msr daifset, #0xf
#ifdef MIPI_PANEL_INIT_TEST
    mov w18, #0 /* panel cleanup required flag */
#endif
    movz x19, #0xfeb5, lsl #16
    adr x0, banner
    bl puts
    adr x0, _start
    mov w1, #16
    bl hex
    adr x0, elmsg
    bl puts
    mrs x0, CurrentEL
    lsr x0, x0, #2
    mov w1, #1
    bl hex
    adr x0, newline
    bl puts
    mov w24, #0
dump_regs:
    adr x20, regs
    adr x21, regs_end
dump_range:
1:  cmp x20, x21
    b.hs 2f
    ldr w22, [x20], #4
    mov x0, x22
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    /* Address is printed before the read, for fault/hang localization. */
    dsb sy
    ldr w0, [x22]
    dsb sy
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b 1b
2:
#ifdef MIPI_PMU_TEST
    cbz w24, pmu_experiment
#ifdef MIPI_REG_PROBE
    cmp w24, #2
    b.eq probe_finished
#endif
#endif
    adr x0, done
    bl puts
#ifdef MIPI_DDR_APP
    ldr w0, [sp, #104]
    ldp x18, x19, [sp, #0]
    ldp x20, x21, [sp, #16]
    ldp x22, x23, [sp, #32]
    ldp x24, x25, [sp, #48]
    ldp x26, x27, [sp, #64]
    ldp x28, x29, [sp, #80]
    ldr x30, [sp, #96]
    add sp, sp, #112
    ret
#else
3:  wfe
    b 3b
#endif
/* UART THRE bounded polling; x0 is character. Clobbers x1,x2 only. */
putc:
    mov w2, #0x8000
4:  ldr w1, [x19, #0x14]
    tbnz w1, #5, 5f
    subs w2, w2, #1
    b.ne 4b
    ret
5:  str w0, [x19]
    ret
puts:
    mov x9, x30
    mov x10, x0
6:  ldrb w0, [x10], #1
    cbz w0, 7f
    bl putc
    b 6b
7:  ret x9
/* x0 value, w1 digits (1..16). */
hex:
    mov x11, x30
    mov x12, x0
    mov w13, w1
    adr x14, digits
8:  subs w13, w13, #1
    lsl w15, w13, #2
    lsr x0, x12, x15
    and x0, x0, #15
    ldrb w0, [x14, x0]
    bl putc
    cbnz w13, 8b
    ret x11
#ifdef MIPI_PMU_TEST
/* Explicit opt-in cold VOP power experiment. No PHY, DSI, DMA or flash writes.
 * Require the actual observed cold state: domain+memory off, both bus ACK/idle
 * asserted; request bits may be zero (automatic idle) or both asserted.
 * Only the dedicated VOP AXI root mux/divider is changed. No rollback here. */
pmu_experiment:
    adr x0, pmu_banner
    bl puts
    /* Verify dedicated VOP root gates and direct ACLK path. */
    mov w23, #1
    ldr w25, =0xfd7c08d0
    ldr w0, [x25]
    mov w1, #0x30f
    tst w0, w1
    b.ne pmu_refuse
    mov w23, #2
    ldr w25, =0xfd7c04cc
    ldr w0, [x25]
    tbnz w0, #9, pmu_refuse
    /* Only accept actual board GPLL=594MHz, normal, powered, locked.
     * No PLL writes. */
    mov w23, #3
    ldr w25, =0xfd7c0280
    ldr w1, [x25]
    ubfx w1, w1, #2, #2
    cmp w1, #1
    b.ne pmu_refuse
    ldr w25, =0xfd7c01c0
    ldr w1, [x25]
    and w1, w1, #0x3ff
    cmp w1, #198
    b.ne pmu_refuse
    ldr w1, [x25, #4]
    tbnz w1, #13, pmu_refuse
    and w1, w1, #0x1ff
    cmp w1, #0x82
    b.ne pmu_refuse
    ldr w1, [x25, #8]
    tst w1, #0xffff
    b.ne pmu_refuse
    ldr w1, [x25, #24]
    tbz w1, #15, pmu_refuse
    /* HCLK/PCLK/low ACLK selectors unchanged. Require observed defaults. */
    mov w23, #4
    ldr w25, =0xfd7c04b8
    ldr w0, [x25]
    and w0, w0, #0x3fff
    cmp w0, #0x40
    b.ne pmu_refuse
    mov w23, #5
    ldr w25, =0xfd8d8150
    ldr w0, [x25]
    tbz w0, #1, pmu_refuse
    mov w23, #6
    ldr w25, =0xfd8d8290
    ldr w0, [x25]
    tbnz w0, #16, pmu_refuse
    mov w23, #7
    ldr w25, =0xfd8d81f8
    ldr w0, [x25]
    tbz w0, #25, pmu_refuse
    mov w23, #8
    ldr w25, =0xfd8d810c
    ldr w0, [x25]
    and w0, w0, #0x6000
    cbz w0, 22f
    cmp w0, #0x6000
    b.ne pmu_refuse
22: mov w23, #9
    ldr w25, =0xfd8d8118
    ldr w0, [x25]
    and w0, w0, #0x6000
    cmp w0, #0x6000
    b.ne pmu_refuse
    mov w23, #10
    ldr w25, =0xfd8d8120
    ldr w0, [x25]
    and w0, w0, #0x6000
    cmp w0, #0x6000
    b.ne pmu_refuse
    mov w23, #11
    mrs x27, cntfrq_el0
    mov x0, #100
    udiv x27, x27, x0
    cbz x27, pmu_refuse
    /* Confirm counter advances before writes. */
    isb
    mrs x0, cntpct_el0
    mov w1, #0x10000
23: isb
    mrs x2, cntpct_el0
    cmp x2, x0
    b.ne 24f
    subs w1, w1, #1
    b.ne 23b
    b pmu_refuse
24: adr x0, pmu_clock
    bl puts
    /* Exclusive VOP cold domain: select GPLL /3 (198MHz).
     * Only bits7:0 of CLKSEL110; leave other clock fields intact. */
    ldr w25, =0xfd7c04b8
    ldr w0, =0x00ff0002
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w0, w1, #0xff
    cmp w0, #2
    b.ne pmu_timeout
    adr x0, pmu_power
    bl puts
    ldr w25, =0xfd8d8150
    mov w0, #0x20000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd8d8290
    mov w26, #0x10000
    mov w28, w26
    bl pmu_poll
    cbnz w0, pmu_timeout
    adr x0, pmu_mem
    bl puts
    ldr w25, =0xfd8d81f8
    mov w26, #0x02000000
    mov w28, #0
    bl pmu_poll
    cbnz w0, pmu_timeout
    adr x0, pmu_idle
    bl puts
    ldr w25, =0xfd8d810c
    mov w0, #0x60000000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd8d8118
    mov w26, #0x6000
    mov w28, #0
    bl pmu_poll
    cbnz w0, pmu_timeout
    ldr w25, =0xfd8d8120
    bl pmu_poll
    cbnz w0, pmu_timeout
    adr x0, pmu_ok
    bl puts
#ifdef MIPI_REG_PROBE
    b probe_start
#else
    b pmu_after
#endif
pmu_refuse:
    adr x0, pmu_bad
    bl puts
    mov w0, w23
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
    b pmu_after
pmu_timeout:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    mov w23, w1
    adr x0, pmu_fail
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov x0, x23
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
pmu_after:
#ifdef MIPI_PANEL_INIT_TEST
    cbnz w18, pg_cleanup
#endif
    adr x0, pmu_after_msg
    bl puts
    mov w24, #1
    b dump_regs
/* x25 address, w26 mask, w28 expected, x27 10ms counter ticks.
 * Additional iteration cap in case the counter stops. w1 last value. */
pmu_poll:
    isb
    mrs x3, cntpct_el0
    mov w4, #0x100000
25: ldr w1, [x25]
    and w2, w1, w26
    cmp w2, w28
    b.eq 26f
    isb
    mrs x2, cntpct_el0
    sub x2, x2, x3
    cmp x2, x27
    b.hs 27f
    subs w4, w4, #1
    b.ne 25b
27: mov w0, #1
    ret
26: mov w0, #0
    ret
#ifdef MIPI_REG_PROBE
/* Dedicated cold board after successful VOP power sequence.
 * Recheck gates and resets; use GPLL /6 SYS for both DSI hosts.
 * No PHY PLL/lane, panel, MMU or VOP configuration writes. */
probe_start:
    adr x0, probe_banner
    bl puts
    mov w23, #0x21
    ldr w25, =0xfd7c08d4
    ldr w0, [x25]
    tst w0, #0xf0
    b.ne probe_refuse
    mov w23, #0x22
    ldr w25, =0xfd7c0ad0
    ldr w0, [x25]
    tst w0, #0x3f0
    b.ne probe_refuse
    mov w23, #0x23
    ldr w25, =0xfd7c0ad4
    ldr w0, [x25]
    ldr w1, =0x3fa
    tst w0, w1
    b.ne probe_refuse
    mov w23, #0x24
    ldr w25, =0xfd7c0804
    ldr w0, [x25]
    tbnz w0, #1, probe_refuse
    ldr w25, =0xfd7c080c
    ldr w0, [x25]
    tbnz w0, #14, probe_refuse
    ldr w25, =0xfd7c0810
    ldr w0, [x25]
    tbnz w0, #3, probe_refuse
    mov w23, #0x25
    ldr w25, =0xfd7c0a0c
    ldr w0, [x25]
    ldr w1, =0xc800
    tst w0, w1
    b.ne probe_refuse
    ldr w25, =0xfd7c0a10
    ldr w0, [x25]
    mov w1, #0x19
    tst w0, w1
    b.ne probe_refuse
    mov w23, #0x26
    ldr w25, =0xfd7f0810
    ldr w0, [x25]
    tbnz w0, #3, probe_refuse
    ldr w25, =0xfd7f0338
    ldr w0, [x25]
    tst w0, #0x1ff
    b.ne probe_refuse
    adr x0, probe_clock
    bl puts
    ldr w25, =0xfd7c04c8
    ldr w0, =0x01ff0005
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w0, w1, #0x1ff
    cmp w0, #5
    b.ne pmu_timeout
    ldr w25, =0xfd7c04cc
    ldr w0, =0x01ff0005
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w0, w1, #0x1ff
    cmp w0, #5
    b.ne pmu_timeout
    adr x0, probe_read
    bl puts
    mov w24, #2
    adr x20, probe_regs
    adr x21, probe_regs_end
    b dump_range
probe_finished:
    adr x0, probe_ok
    bl puts
#ifdef MIPI_PANEL_GPIO_TEST
    b panel_gpio_test
#endif
#ifdef MIPI_PLL_TEST
    b phy_pll_test
#else
    b pmu_after
#endif
#ifdef MIPI_PANEL_GPIO_TEST
/* Board-specific: LubanCat-4IO EBF410125 DSI0. Confirm hardware before use.
 * No PHY/DSI transmission, no VOP scanout. Backlight GPIO held low.
 * GPIO v2 split hiword masks and RK3588 IOC mux only. */
.balign 4
panel_gpio_test:
    adr x0, pg_banner
    bl puts
    ldr w25, =0xfd7f0814
    ldr w1, [x25]
    tbnz w1, #5, pg_refuse
    ldr w25, =0xfd7c0840
    ldr w1, [x25]
    tbnz w1, #14, pg_refuse
    ldr w25, =0xfd8a0078
    ldr w1, [x25]
    ldr w0, =0x01000c2b
    cmp w1, w0
    b.eq pg_gpio1
    ldr w0, =0x0101157c
    cmp w1, w0
    b.eq pg_gpio1
    ldr w0, =0x010219c8
    cmp w1, w0
    b.ne pg_refuse
pg_gpio1:
    ldr w25, =0xfec20078
    ldr w1, [x25]
    ldr w0, =0x01000c2b
    cmp w1, w0
    b.eq pg_config
    ldr w0, =0x0101157c
    cmp w1, w0
    b.eq pg_config
    ldr w0, =0x010219c8
    cmp w1, w0
    b.ne pg_refuse
pg_config:
    adr x0, pg_dark_msg
    bl puts
    /* GPIO1_A2 PWM0 M2 -> GPIO low: latch then direction then mux. */
    ldr w25, =0xfec20000
    ldr w0, =0x00040000
    str w0, [x25]
    ldr w0, =0x00040004
    str w0, [x25, #8]
    dsb sy
    ldr w25, =0xfd5f8020
    ldr w0, =0x0f000000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0xf00
    b.ne pg_refuse
    ldr w25, =0xfec20008
    ldr w1, [x25]
    tbz w1, #2, pg_refuse
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbnz w1, #2, pg_refuse
    /* GPIO0_B7 reset active low. PMU2 mux and BUS mux. */
    adr x0, pg_reset_msg
    bl puts
    ldr w25, =0xfd8a0000
    ldr w0, =0x80000000
    str w0, [x25]
    ldr w0, =0x80008000
    str w0, [x25, #8]
    dsb sy
    ldr w25, =0xfd5f4000
    ldr w0, =0xf0000000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0xf000
    b.ne pg_refuse
    ldr w25, =0xfd5f800c
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0xf000
    b.ne pg_refuse
    ldr w25, =0xfd8a0008
    ldr w1, [x25]
    tbz w1, #15, pg_refuse
    ldr w25, =0xfd8a0070
    ldr w1, [x25]
    tbnz w1, #15, pg_refuse
    /* GPIO1_C0 active-high panel switch. High half of GPIO DR/DDR. */
    adr x0, pg_power_msg
    bl puts
    ldr w25, =0xfec20004
    mov w0, #0x10000
    str w0, [x25]
    ldr w0, =0x00010001
    str w0, [x25, #8]
    dsb sy
    ldr w25, =0xfd5f8030
    mov w0, #0xf0000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0xf
    b.ne pg_refuse
    ldr w25, =0xfec2000c
    ldr w1, [x25]
    tbz w1, #0, pg_refuse
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbnz w1, #16, pg_refuse
    /* Power-off interval then enable; reset already asserted. */
#ifdef MIPI_PANEL_INIT_TEST
    mov w18, #1
#endif
    mov x0, #20
    bl pg_wait_ms
    cbnz w0, pg_cleanup
    ldr w25, =0xfec20004
    ldr w0, =0x00010001
    str w0, [x25]
    dsb sy
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #16, pg_fail
    mov x0, #16
    bl pg_wait_ms
    cbnz w0, pg_cleanup
    ldr w25, =0xfd8a0000
    ldr w0, =0x80008000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd8a0070
    ldr w1, [x25]
    tbz w1, #15, pg_fail
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, pg_cleanup
    adr x0, pg_ok
    bl puts
#ifdef MIPI_PANEL_INIT_TEST
    b phy_pll_test
#else
    b pg_cleanup
#endif
pg_fail:
    adr x0, pg_bad
    bl puts
    b pg_cleanup
pg_refuse:
    mov w16, w1
    adr x0, pg_refused
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b pmu_after
pg_cleanup:
#ifdef MIPI_PANEL_INIT_TEST
    mov w18, #0
#endif
    /* Assert reset, turn off panel switch, keep backlight low. */
    ldr w25, =0xfd8a0000
    ldr w0, =0x80000000
    str w0, [x25]
    ldr w25, =0xfec20004
    mov w0, #0x10000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd8a0070
    ldr w1, [x25]
    tbnz w1, #15, pg_off_fail
    ldr w25, =0xfec20070
    ldr w1, [x25]
    ldr w0, =0x10004
    tst w1, w0
    b.ne pg_off_fail
    adr x0, pg_off
    bl puts
    b pmu_after
pg_off_fail:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, pg_off_bad
    bl puts
    b pmu_after
/* Wait x0 milliseconds, bounded counter loop. x27=10ms ticks. */
pg_wait_ms:
    mul x4, x0, x27
    mov x0, #10
    udiv x4, x4, x0
    isb
    mrs x3, cntpct_el0
    mov w5, #0x1000000
pg_wait_loop:
    isb
    mrs x2, cntpct_el0
    sub x2, x2, x3
    cmp x2, x4
    b.hs pg_wait_ok
    subs w5, w5, #1
    b.ne pg_wait_loop
    mov w0, #1
    ret
pg_wait_ok:
    mov w0, #0
    ret
pg_banner: .asciz "[PANEL-GPIO] LubanCat-4IO DSI0 only; no DSI traffic\r\n"
pg_dark_msg: .asciz "[PANEL-GPIO] backlight GPIO1_A2 low\r\n"
pg_reset_msg: .asciz "[PANEL-GPIO] GPIO0_B7 reset asserted\r\n"
pg_power_msg: .asciz "[PANEL-GPIO] GPIO1_C0 power cycle and reset timing\r\n"
pg_ok: .asciz "[PANEL-GPIO] POWER/RESET GPIO READBACK PASS\r\n"
pg_bad: .asciz "[PANEL-GPIO] POWER/RESET READBACK FAILED\r\n"
pg_refused: .asciz "[PANEL-GPIO] REFUSED at "
pg_off: .asciz "[PANEL-GPIO] panel off, reset asserted, backlight low\r\n"
pg_off_bad: .asciz "[PANEL-GPIO] SHUTDOWN READBACK FAILED; power cycle\r\n"
.balign 4
#endif
#ifdef MIPI_PLL_TEST
/* Isolated DCPHY0 PLL-only experiment, no lane enable or panel traffic.
 * 24MHz * 2 * 80 / (1 * 4) = 960MHz, VCO 3840MHz.
 * Vendor samsung_mipi_dcphy.c bias/PLL configuration and lock sequence. */
phy_pll_test:
    adr x0, pll_banner
    bl puts
    mov w23, #0x31
    ldr w25, =0xfde2000c
    ldr w0, [x25]
    tbnz w0, #0, probe_refuse
    mov w23, #0x32
    ldr w25, =0xfd5e8000
    ldr w0, [x25]
    tbnz w0, #0, probe_refuse
    mov w23, #0x33
    ldr w29, =0xfeda0000
    ldr w0, [x29, #0x100]
    tbnz w0, #12, probe_refuse
    ldr w0, [x29, #0x140]
    tbnz w0, #0, probe_refuse
    add x25, x29, #0x300
    mov w26, #5
30: ldr w0, [x25]
    add x25, x25, #0x100
    tbnz w0, #0, probe_refuse
    subs w26, w26, #1
    b.ne 30b
#ifdef MIPI_HOST_TEST
    /* Vendor host pre-enable order: reset/configure before PHY power. */
    adr x0, host_cfg_msg
    bl puts
    ldr w17, =0xfde20000
    ldr w25, =0xfd7c0ad4
    ldr w0, =0x00100010
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbz w1, #4, host_pre_fail
    mov x0, #500
    bl host_delay
    cbnz w0, host_pre_fail
    ldr w0, =0x00100000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbnz w1, #4, host_pre_fail
    str wzr, [x17, #0x10]
    dsb sy
    mov x0, #100
    bl host_delay
    cbnz w0, host_pre_fail
    mov w0, #7
    str w0, [x17, #0x10]
    str wzr, [x17, #0x0c]
    mov w0, #1
    str w0, [x17, #0x24]
    mov w0, #0x130
    str w0, [x17, #0x100]
    mov w0, #0x301
    str w0, [x17, #0x104]
    ldr w0, =0x1d3aa
    str w0, [x17, #0x134]
    ldr w0, =0x9b27
    str w0, [x17, #0x13c]
    ldr w0, =0xc5330
    str w0, [x17, #0x10c]
    ldr w0, =0xa99a1
    str w0, [x17, #0x114]
    mov w0, #2
    str w0, [x17, #0x200]
    str wzr, [x17, #0x204]
    str wzr, [x17, #0x404]
    str wzr, [x17, #0x414]
    str wzr, [x17, #0x424]
    str wzr, [x17, #0x434]
    str wzr, [x17, #0x444]
    str wzr, [x17, #0x454]
    str wzr, [x17, #0x464]
    dsb sy
    ldr w1, [x17, #0x100]
    cmp w1, #0x130
    b.ne host_pre_fail
    ldr w1, [x17, #0x104]
    cmp w1, #0x301
    b.ne host_pre_fail
    adr x0, host_cfg_ok
    bl puts
#endif
    /* Assert PHY0 master reset (SRST_M_MIPI_DCPHY0, ID 786499). */
    adr x0, pll_reset
    bl puts
    ldr w25, =0xfd7f0a10
    ldr w0, =0x00080008
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbz w1, #3, pmu_timeout
    adr x0, pll_cfg
    bl puts
    mov w0, #0x10
    str w0, [x29]
    mov w0, #0x110
    str w0, [x29, #4]
    mov w0, #0x3223
    str w0, [x29, #8]
    /* Keep unrelated fields; clear SSC and program integer PLL. */
    ldr w0, [x29, #0x100]
    ldr w1, =0x73f
    bic w0, w0, w1
    orr w0, w0, #1
    orr w0, w0, #0x200
    str w0, [x29, #0x100]
    str wzr, [x29, #0x104]
    ldr w0, [x29, #0x108]
    bic w0, w0, #0x3ff
    mov w1, #0x50
    orr w0, w0, w1
    str w0, [x29, #0x108]
    ldr w0, [x29, #0x110]
    bic w0, w0, #0x800
    str w0, [x29, #0x110]
    mov w0, #0x500
    str w0, [x29, #0x114]
    mov w0, #0xf000
    str w0, [x29, #0x11c]
    str w0, [x29, #0x120]
    dsb sy
#ifdef MIPI_LANE_TEST
    /* Vendor 960Mbps table: 38,15,3,59,39,5,52,29,5. */
    adr x0, lane_cfg_msg
    bl puts
    mov w0, #0xf000
    str w0, [x29, #0x300]
    mov w0, #0x71bb
    str w0, [x29, #0x308]
    mov w0, #0x11d0
    str w0, [x29, #0x330]
    mov w0, #0xf26
    str w0, [x29, #0x334]
    mov w0, #0x53b
    str w0, [x29, #0x338]
    mov w0, #3
    str w0, [x29, #0x33c]
    mov w0, #0x1f4
    str w0, [x29, #0x340]
    add x25, x29, #0x400
    mov w26, #4
lane_timing_loop:
    mov w0, #0x7100
    str w0, [x25, #8]
    mov w0, #0x11d0
    str w0, [x25, #0x30]
    mov w0, #0x527
    str w0, [x25, #0x34]
    mov w0, #0x534
    str w0, [x25, #0x38]
    mov w0, #0x30
    str w0, [x25, #0x3c]
    mov w0, #0x1f4
    str w0, [x25, #0x40]
    add x25, x25, #0x100
    subs w26, w26, #1
    b.ne lane_timing_loop
    dsb sy
#endif
    adr x0, pll_enable
    bl puts
    ldr w0, [x29, #0x100]
    orr w0, w0, #0x1000
    str w0, [x29, #0x100]
    dsb sy
    add x25, x29, #0x140
    mov w26, #1
    mov w28, #1
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
    mov w23, w0
    cbnz w23, pll_lock_fail
    adr x0, pll_ok
    bl puts
#ifdef MIPI_LANE_TEST
    b lane_enable
#else
    b pll_disable
#endif
pll_lock_fail:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, pll_bad
    bl puts
pll_disable:
    /* Never leave PLL running after the diagnostic, keep lanes disabled. */
    ldr w0, [x29, #0x100]
    bic w0, w0, #0x1000
    str w0, [x29, #0x100]
    dsb sy
    ldr w1, [x29, #0x100]
    add x25, x29, #0x100
    tbnz w1, #12, pmu_timeout
    adr x0, pll_done
    bl puts
    /* Leave master reset asserted, as this is an isolated cold boot.
     * No further PHY start, power-cycle after test. */
    b pmu_after
#ifdef MIPI_LANE_TEST
lane_enable:
    adr x0, lane_enable_msg
    bl puts
    /* Vendor order: clock then data 3,2,1,0. */
    add x25, x29, #0x300
    mov w0, #0x2000
    str w0, [x25, #4]
    ldr w0, [x25]
    orr w0, w0, #1
    str w0, [x25]
    add x25, x29, #0x700
    mov w26, #4
lane_enable_loop:
    mov w0, #0x2000
    str w0, [x25, #4]
    ldr w0, [x25]
    orr w0, w0, #1
    str w0, [x25]
    sub x25, x25, #0x100
    subs w26, w26, #1
    b.ne lane_enable_loop
    dsb sy
    ldr w25, =0xfd7f0a10
    ldr w0, =0x00080000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbnz w1, #3, lane_fail
    /* Wait 100us based on the confirmed 10ms counter budget. */
    mov x0, #100
    udiv x4, x27, x0
    isb
    mrs x3, cntpct_el0
    mov w5, #0x100000
lane_delay:
    isb
    mrs x2, cntpct_el0
    sub x2, x2, x3
    cmp x2, x4
    b.hs lane_check_start
    subs w5, w5, #1
    b.ne lane_delay
    b lane_fail
lane_check_start:
    adr x0, lane_check_msg
    bl puts
    add x25, x29, #0x300
    mov w23, #5
    mov w26, #3
    mov w28, #3
lane_check_loop:
    bl pmu_poll
    cbnz w0, lane_fail
    mov w16, w1
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    add x25, x25, #0x100
    subs w23, w23, #1
    b.ne lane_check_loop
    add x25, x29, #0x140
    mov w26, #1
    mov w28, #1
    bl pmu_poll
    cbnz w0, lane_fail
    adr x0, lane_ok_msg
    bl puts
#ifdef MIPI_HOST_TEST
    b host_start
#else
    b lane_cleanup
#endif
lane_fail:
    mov w16, w1
    adr x0, lane_fail_msg
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
lane_cleanup:
    /* Stop lanes first, then assert master reset and disable PLL. */
    add x25, x29, #0x300
    mov w26, #5
lane_disable_loop:
    ldr w0, [x25]
    bic w0, w0, #1
    str w0, [x25]
    add x25, x25, #0x100
    subs w26, w26, #1
    b.ne lane_disable_loop
    dsb sy
    ldr w25, =0xfd7f0a10
    ldr w0, =0x00080008
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbz w1, #3, lane_cleanup_fail
    add x25, x29, #0x300
    mov w26, #5
lane_verify_off:
    ldr w1, [x25]
    tbnz w1, #0, lane_cleanup_fail
    add x25, x25, #0x100
    subs w26, w26, #1
    b.ne lane_verify_off
    adr x0, lane_off_msg
    bl puts
    b pll_disable
lane_cleanup_fail:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, lane_cleanup_bad
    bl puts
    b pll_disable
lane_cleanup_bad: .asciz "[PHY-LANE] CLEANUP verification FAILED; power cycle required\r\n"
#ifdef MIPI_HOST_TEST
.balign 4
/* x0 divisor of confirmed 10ms ticks; preserve x25 and x27. */
host_delay:
    udiv x4, x27, x0
    cbz x4, host_delay_fail
    isb
    mrs x3, cntpct_el0
    mov w5, #0x100000
host_delay_loop:
    isb
    mrs x2, cntpct_el0
    sub x2, x2, x3
    cmp x2, x4
    b.hs host_delay_ok
    subs w5, w5, #1
    b.ne host_delay_loop
host_delay_fail:
    mov w0, #1
    ret
host_delay_ok:
    mov w0, #0
    ret
host_pre_fail:
    adr x0, host_pre_bad
    bl puts
    /* APB may be held in reset; avoid host access on preflight failure. */
    b pmu_after
host_start:
    adr x0, host_start_msg
    bl puts
    mov w0, #1
    str w0, [x17, #0xc]
    dsb sy
    ldr w1, [x17, #0xc]
    add x25, x17, #0xc
    tbz w1, #0, host_fail
    mov w0, #2
    str w0, [x17, #0x18]
    dsb sy
    add x25, x17, #0x1c
    mov w26, #7
    mov w28, #2
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
    cbnz w0, host_fail
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    bl pmu_poll
    cbnz w0, host_fail
    adr x0, host_ok_msg
    bl puts
#ifdef MIPI_PANEL_INIT_TEST
    b panel_send
#elif defined(MIPI_TX_TEST)
    b tx_test
#else
    b host_stop
#endif
host_fail:
    mov w16, w1
    adr x0, host_fail_msg
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
host_stop:
    /* Capture status, no FIFO reads or writes. Host power off before PHY. */
    adr x0, host_status_msg
    bl puts
    adr x20, host_regs
    adr x21, host_regs_end
host_dump_loop:
    cmp x20, x21
    b.hs host_power_off
    ldr w22, [x20], #4
    mov x0, x22
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    ldr w0, [x22]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b host_dump_loop
host_power_off:
    str wzr, [x17, #0xc]
    dsb sy
    ldr w1, [x17, #0xc]
    tbnz w1, #0, host_off_fail
    str wzr, [x17, #0x10]
    dsb sy
    adr x0, host_off_msg
    bl puts
    b lane_cleanup
host_off_fail:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, host_off_bad
    bl puts
    b lane_cleanup
#ifdef MIPI_TX_TEST
/* Empty connector only: exercise CRI short/long LP writes, no BTA read.
 * No panel power/reset/backlight or VOP scanout. Internal completion only. */
.balign 4
tx_test:
    adr x0, tx_banner
    bl puts
    /* Keep noncontinuous clock for this isolated LP-only test. */
    ldr w0, [x17, #0x20c]
    orr w0, w0, #0x100000
    str w0, [x17, #0x20c]
    dsb sy
    ldr w1, [x17, #0x20c]
    add x25, x17, #0x20c
    tbz w1, #20, host_fail
    adr x0, tx_short_msg
    bl puts
    /* DCS short write, VC0, NOP 00, LP flag bit24. */
    ldr w0, =0x01000005
    str w0, [x17, #0x2c0]
    dsb sy
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    mov x18, x27
    mov x0, #10
    udiv x27, x27, x0
    bl pmu_poll
    mov x27, x18
    cbnz w0, host_fail
    adr x0, tx_short_ok
    bl puts
    bl tx_irq_check
    cbnz w0, tx_irq_fail
    adr x0, tx_long_msg
    bl puts
    /* Use the first known panel command B9 FF 83 99 as test bytes.
     * Only with connector empty, do not send to an unpowered panel. */
    ldr w0, =0x9983ffb9
    str w0, [x17, #0x2c4]
    dsb sy
    ldr w0, =0x01000439
    str w0, [x17, #0x2c0]
    dsb sy
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    mov x18, x27
    mov x0, #10
    udiv x27, x27, x0
    bl pmu_poll
    mov x27, x18
    cbnz w0, host_fail
    adr x0, tx_long_ok
    bl puts
    bl tx_irq_check
    cbnz w0, tx_irq_fail
    adr x0, tx_ok
    bl puts
    b host_stop
/* Read every documented IRQ status, return nonzero if any status flagged.
 * No nested calls, preserve x17, x27, x29. w1 first nonzero, x25 its addr. */
tx_irq_check:
    adr x6, tx_irq_offsets
    mov w7, #8
tx_irq_loop:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, tx_irq_nonzero
    subs w7, w7, #1
    b.ne tx_irq_loop
    mov w0, #0
    ret
tx_irq_nonzero:
    mov w0, #1
    ret
tx_irq_fail:
    mov w16, w1
    adr x0, tx_irq_bad
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b host_stop
.balign 4
tx_irq_offsets:
    .word 0x14,0x400,0x410,0x420,0x430,0x440,0x450,0x460
tx_banner: .asciz "[DSI-TX] isolated LP test; panel must be disconnected\r\n"
tx_short_msg: .asciz "[DSI-TX] DCS short NOP 05\r\n"
tx_short_ok: .asciz "[DSI-TX] short CRI drained\r\n"
tx_long_msg: .asciz "[DSI-TX] DCS long 39, WC=4\r\n"
tx_long_ok: .asciz "[DSI-TX] long CRI drained\r\n"
tx_ok: .asciz "[DSI-TX] BOTH PACKETS CRI COMPLETE; IRQ STATUS ZERO\r\n"
tx_irq_bad: .asciz "[DSI-TX] IRQ STATUS NONZERO "
.balign 4
#endif
#ifdef MIPI_PANEL_INIT_TEST
.balign 4
/* Packet state: x20 current record, x21 end, w22 count, w23 delay.
 * x18 is reserved for power cleanup, x17 Host base, x27 10ms ticks.
 * Vendor format [type, delay_ms, len, payload]. No panel reads or ACK request. */
panel_send:
    adr x0, panel_send_msg
    bl puts
    ldr w0, [x17, #0x20c]
    orr w0, w0, #0x100000
    str w0, [x17, #0x20c]
    dsb sy
    ldr w1, [x17, #0x20c]
    mov w22, #0
    add x25, x17, #0x20c
    tbz w1, #20, panel_fail
    /* Noncontinuous clock retained until video is implemented. */
    adr x20, panel_init_packets
    adr x21, panel_init_end
    mov w22, #0
panel_record:
    cmp x20, x21
    b.eq panel_sequence_done
    add x0, x20, #3
    cmp x0, x21
    b.hi panel_fail
    ldrb w6, [x20], #1
    ldrb w23, [x20], #1
    ldrb w7, [x20], #1
    cbz w7, panel_fail
    add x0, x20, x7
    cmp x0, x21
    b.hi panel_fail
    add w22, w22, #1
    adr x0, panel_packet_msg
    bl puts
    mov w0, w22
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
    /* Prior packet must be drained before filling FIFO. */
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    bl pmu_poll
    cbnz w0, panel_fail
    cmp w6, #0x39
    b.eq panel_long
    cmp w6, #0x05
    b.eq panel_short_one
    cmp w6, #0x15
    b.ne panel_fail
    cmp w7, #2
    b.ne panel_fail
    ldrb w0, [x20], #1
    ldrb w1, [x20], #1
    orr w16, w6, w0, lsl #8
    orr w16, w16, w1, lsl #16
    b panel_header
panel_short_one:
    cmp w7, #1
    b.ne panel_fail
    ldrb w0, [x20], #1
    orr w16, w6, w0, lsl #8
    b panel_header
panel_long:
    /* Pack little endian 32-bit payload words; zero pad final word. */
    orr w16, w6, w7, lsl #8
    mov w8, w7
panel_word:
    mov w0, #0
    mov w6, #0
panel_byte:
    ldrb w1, [x20], #1
    lsl w1, w1, w6
    orr w0, w0, w1
    subs w8, w8, #1
    b.eq panel_write_word
    add w6, w6, #8
    cmp w6, #32
    b.lo panel_byte
panel_write_word:
    str w0, [x17, #0x2c4]
    cbnz w8, panel_word
panel_header:
    orr w16, w16, #0x1000000
    dsb sy
    str w16, [x17, #0x2c0]
    dsb sy
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    bl pmu_poll
    cbnz w0, panel_fail
    /* Inspect all documented IRQ groups after each transfer. */
    adr x6, panel_irq_offsets
    mov w7, #8
panel_irq_loop:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, panel_fail
    subs w7, w7, #1
    b.ne panel_irq_loop
    cbz w23, panel_record
    mov w0, w23
    bl pg_wait_ms
    cbnz w0, panel_fail
    b panel_record
panel_sequence_done:
    adr x0, panel_init_end
    cmp x21, x0
    b.ne panel_exit_done
    adr x0, panel_init_ok
    bl puts
    mov x0, #35
    bl pg_wait_ms
    cbnz w0, panel_fail
#ifdef MIPI_PANEL_READ_TEST
    b panel_read_power
panel_read_resume:
#endif
    adr x20, panel_exit_packets
    adr x21, panel_exit_end
    b panel_record
panel_exit_done:
    adr x0, panel_exit_ok
    bl puts
    b host_stop
panel_fail:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    mov w16, w1
    adr x0, panel_bad
    bl puts
    mov w0, w22
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b host_stop
#ifdef MIPI_VIDEO_TEST
.balign 4
/* VP2 hardware colorbar, no framebuffer DMA or backlight. Cold diagnostic.
 * GPLL already verified 594MHz, /9 DCLK 66MHz, core/out /2 -> 33MHz,
 * 4 pixels/cycle -> 132MHz (60.285Hz, +0.475% vs vendor). */
video_test:
    adr x0, vid_banner
    bl puts
    ldr w25, =0xfdd90060
    ldr w1, [x25]
    mov w0, #0x8f00
    and w1, w1, w0
    cmp w1, w0
    b.ne vid_refuse
    /* All cluster and esmart power domains must be off. */
    ldr w25, =0xfdd90028
    ldr w1, [x25]
    cbnz w1, vid_refuse
    ldr w25, =0xfdd900c0
    ldr w1, [x25]
    cbnz w1, vid_refuse
    ldr w25, =0xfdd90e00
    ldr w1, [x25]
    tbnz w1, #31, vid_gates
    b vid_refuse
vid_gates:
    ldr w25, =0xfd7c08d0
    ldr w1, [x25]
    tbnz w1, #12, vid_refuse
    ldr w25, =0xfd7c08d4
    ldr w1, [x25]
    tbnz w1, #1, vid_refuse
    ldr w25, =0xfd7c04c0
    ldr w0, =0x187f0008
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w1, w1, #0x7f
    cmp w1, #8
    b.ne vid_refuse
    ldr w1, [x25]
    tst w1, #0x1800
    b.ne vid_refuse
    adr x0, vid_clock_ok
    bl puts
    ldr w24, =0xfdd90000
    /* Dedicated VP2 only. All other interfaces still disabled. */
    ldr w0, [x24, #0x30]
    orr w0, w0, #0x10000000
    str w0, [x24, #0x30]
    ldr w0, [x24, #0x2c]
    bic w0, w0, #0x800
    bic w0, w0, #0x3000000
    str w0, [x24, #0x2c]
#ifdef MIPI_IPI_TEST
    /* No planes attached: vendor sets VP0/1/2 mux=8, VP3=7.
     * Preserve per-window port routing; all window domains remain off. */
    ldr w0, [x24, #0x600]
    bic w0, w0, #4
    orr w0, w0, #0x10000000
    str w0, [x24, #0x600]
    ldr w0, [x24, #0x608]
    and w0, w0, #0xffff0000
    mov w1, #0x7888
    orr w0, w0, w1
    str w0, [x24, #0x608]
    /* VP2 pre_scan_max_dly=52; 7 mixers minus port_mux=8 -> -2.
     * bg_dly=54, prescan=54+540-1=593. */
    ldr w0, [x24, #0x6e8]
    and w0, w0, #0xffffff
    mov w1, #0x36000000
    orr w0, w0, w1
    str w0, [x24, #0x6e8]
#endif
    adr x20, vid_vop_regs
    adr x21, vid_vop_end
vid_vop_loop:
    ldp w6, w7, [x20], #8
    str w7, [x24, x6]
    cmp x20, x21
    b.lo vid_vop_loop
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    /* Vendor waits for cfg_done to clear at a frame boundary. In standby
     * active register readback can still show reset values. Keep IF_EN=0
     * and all window domains off while testing the local timing generator. */
    adr x0, vid_pending
    bl puts
    ldr w0, [x24]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    ldr w0, [x24, #0xe00]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    /* Match U-Boot: cfg_done then standby clear, use intended value, not
     * stale active register contents. No physical interface enabled. */
    str wzr, [x24, #0xe00]
    dsb sy
    add x25, x24, #0xe00
    mov w26, #0x80000000
    mov w28, #0
    lsl x27, x27, #2
    bl pmu_poll
    lsr x27, x27, #2
    cbnz w0, vid_fail
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, vid_fail
    adr x0, vid_latched
    bl puts
    adr x20, vid_vop_regs
    adr x21, vid_vop_end
vid_vop_check:
    ldp w6, w7, [x20], #8
    add x25, x24, x6
    ldr w1, [x25]
    cmp w6, #0xe00
    b.ne vid_check_other
    /* DSP_CTRL now active: programmed RGB888, standby cleared. */
    mov w7, #0
vid_check_other:
    cmp w1, w7
    b.ne vid_fail
    cmp x20, x21
    b.lo vid_vop_check
    /* Verify timing latched before connecting to the panel. Restore
     * standby to follow original host-video-before-VP-enable sequence. */
    mov w0, #0x80000000
    str w0, [x24, #0xe00]
    dsb sy
    add x25, x24, #0xe00
    mov w26, #0x80000000
    mov w28, #0x80000000
    bl pmu_poll
    cbnz w0, vid_fail
    /* RGB888 to DSI0; vendor GRF depth=5 and format=0. */
    ldr w25, =0xfd5a4000
    ldr w0, =0x00ff0050
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w1, w1, #0xff
    cmp w1, #0x50
    b.ne vid_fail
    adr x20, vid_dsi_regs
    adr x21, vid_dsi_end
vid_dsi_loop:
    ldp w6, w7, [x20], #8
    str w7, [x17, x6]
    cmp x20, x21
    b.lo vid_dsi_loop
    ldr w0, [x17, #0x104]
    bic w0, w0, #1
    str w0, [x17, #0x104]
    dsb sy
    adr x0, vid_cfg_ok
    bl puts
    /* Connect VP2 to DSI0 and enter video mode while VP2 in standby. */
    mov w0, #0x40
    str w0, [x24, #0x28]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov w0, #3
    str w0, [x17, #0x18]
    dsb sy
    add x25, x17, #0x1c
    mov w26, #7
    mov w28, #3
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
    cbnz w0, vid_fail
    adr x0, vid_mode_ok
    bl puts
    /* Program line flag and clear stale flags, no IRQ enable. */
    ldr w0, =0x07990799
    str w0, [x24, #0x78]
    mov w0, #0x00040004
    str w0, [x24, #0xc4]
    str wzr, [x24, #0xe00]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    add x25, x24, #0xcc
    mov w26, #4
    mov w28, #4
    lsl x27, x27, #2
    bl pmu_poll
    lsr x27, x27, #2
    cbnz w0, vid_fail
    mov w0, #0x00040004
    str w0, [x24, #0xc4]
    dsb sy
    mov w28, #0
    bl pmu_poll
    cbnz w0, vid_fail
    mov w28, #4
    lsl x27, x27, #2
    bl pmu_poll
    lsr x27, x27, #2
    cbnz w0, vid_fail
    adr x0, vid_scan_ok
    bl puts
#ifdef MIPI_IPI_TEST
    /* Follow active-CRTC colorbar sequence in vendor Linux. */
    mov w0, #3
    str w0, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, vid_fail
    add x25, x24, #0xe08
    ldr w1, [x25]
    and w1, w1, #3
    cmp w1, #3
    b.ne vid_fail
    adr x0, ipi_latched_msg
    bl puts
    /* Measure actual VP2 vertical counter and IPI status while running. */
    adr x20, ipi_debug_regs
    adr x21, ipi_debug_end
ipi_debug_loop:
    ldr w25, [x20], #4
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    ldr w0, [x25]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    cmp x20, x21
    b.lo ipi_debug_loop
#endif
    /* Inspect DSI status before stopping. */
    adr x6, panel_irq_offsets
    mov w7, #8
vid_irq_loop:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, vid_fail
    subs w7, w7, #1
    b.ne vid_irq_loop
    adr x0, vid_irq_ok
    bl puts
#ifdef MIPI_IPI_TEST
    b ipi_gpio_show
#elif defined(MIPI_BACKLIGHT_TEST)
    b bl_test
#else
    b vid_stop
#endif
#ifdef MIPI_IPI_TEST
.balign 4
ipi_gpio_show:
#ifdef MIPI_PWM_OUTPUT_TEST
    b pwm_output_test
#endif
#ifdef MIPI_FB_TEST
    b fb_test
#endif
#ifdef MIPI_HALF_TEST
    /* Measure a complete frame using two successive line-flag events. */
    add x25, x24, #0xcc
    mov w26, #4
    mov w0, #0x00040004
    str w0, [x24, #0xc4]
    dsb sy
    mov w28, #0
    bl pmu_poll
    cbnz w0, ipi_frame_bad
    mov w28, #4
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, ipi_frame_bad
    isb
    mrs x20, cntpct_el0
    mov w0, #0x00040004
    str w0, [x24, #0xc4]
    dsb sy
    mov w28, #0
    bl pmu_poll
    cbnz w0, ipi_frame_bad
    mov w28, #4
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, ipi_frame_bad
    isb
    mrs x21, cntpct_el0
    sub x21, x21, x20
    mrs x22, cntfrq_el0
    cbz x22, ipi_frame_bad
    ldr w0, =1000000
    mul x21, x21, x0
    udiv x21, x21, x22
    adr x0, ipi_frame_msg
    bl puts
    mov x0, x21
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b ipi_frame_done
ipi_frame_bad:
    adr x0, ipi_frame_bad_msg
    bl puts
ipi_frame_done:
#endif
    /* GPIO is already configured low by panel prepare. No PWM access. */
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #16, vid_fail
    ldr w25, =0xfec20000
    mov w0, #0x40004
    str w0, [x25]
    dsb sy
    adr x0, ipi_show_msg
    bl puts
    mov w23, #100
ipi_show_loop:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, ipi_show_off
    subs w23, w23, #1
    b.ne ipi_show_loop
    /* Switch to horizontal pattern for a second observable phase. */
    mov w0, #1
    str w0, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    adr x0, ipi_show2_msg
    bl puts
    mov w23, #100
ipi_show2_loop:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, ipi_show_off
    subs w23, w23, #1
    b.ne ipi_show2_loop
#ifdef MIPI_HALF_TEST
    /* Vendor background RGB888 -> 10-bit component fields.
     * No window DMA; no resolution/clock change. */
    str wzr, [x24, #0xe08]
    ldr w0, =0x3fc00000
    str w0, [x24, #0xe2c]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, ipi_show_off
    adr x0, ipi_red_msg
    bl puts
    mov w23, #60
ipi_red_loop:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, ipi_show_off
    subs w23, w23, #1
    b.ne ipi_red_loop
    ldr w0, =0x000ff000
    str w0, [x24, #0xe2c]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, ipi_show_off
    adr x0, ipi_green_msg
    bl puts
    mov w23, #60
ipi_green_loop:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, ipi_show_off
    subs w23, w23, #1
    b.ne ipi_green_loop
#endif
ipi_show_off:
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    adr x0, ipi_off_msg
    bl puts
    b vid_stop
#ifdef MIPI_HALF_TEST
ipi_frame_msg: .asciz "[IPI] FRAME PERIOD us (hex) = "
ipi_frame_bad_msg: .asciz "[IPI] frame measurement failed\r\n"
ipi_red_msg: .asciz "[IPI] SOLID RED background 3s\r\n"
ipi_green_msg: .asciz "[IPI] SOLID GREEN background 3s\r\n"
#endif
#ifdef MIPI_FB_TEST
.balign 4
/* Cold MaskROM only; no OS or other masters using reserved test area.
 * ESMART0 has no separately switchable power domain (vendor pd table).
 * CPU physical 0x10000000..0x107e8fff, XRGB/ARGB8888, 4320 bytes/row.
 * Do not touch DDR firmware or flash. */
fb_test:
#ifdef MIPI_FB_WINDOW_TEST
    mov w29, #0 /* firewall change pending; preserved across helpers */
#endif
    adr x0, fb_banner
    bl puts
    mrs x0, sctlr_el3
    tbnz x0, #0, fb_refuse
    ldr w25, =0xfdd97e04
    ldr w1, [x25]
    cmp w1, #0x18
    b.ne fb_refuse
    ldr w25, =0xfdd97f04
    ldr w1, [x25]
    cmp w1, #0x18
    b.ne fb_refuse
    ldr w25, =0xfdd91810
    mov w7, #4
fb_regions_check:
    ldr w1, [x25]
    tbnz w1, #0, fb_refuse
    add x25, x25, #0x30
    subs w7, w7, #1
    b.ne fb_regions_check
#ifdef MIPI_C_DRAW_TEST
    /* CODE472 cold-only: reserve a separate 16KiB stack at
     * 0x10800000..0x10803fff, outside the test DMA aperture.
     * AAPCS64 preserves x19..x29; GCC reserves x18; restore x17 DSI.
     * Never use inherited SP for C before this explicit setup. */
    mov x28, sp
    ldr w0, =0x10804000
    mov sp, x0
    bl code472_draw_demo
    mov sp, x28
    ldr w17, =0xfde20000
    cbnz w0, fb_refuse
    adr x0, fb_c_draw_ok
    bl puts
    ldr w20, =0x10000000
    ldr w21, =0x107e9000
#else
    /* Fill four 540x960 quadrants with opaque ARGB8888. */
    ldr w20, =0x10000000
    mov x21, x20
    mov w6, #1920
fb_row:
    cmp w6, #960
    b.ls fb_bottom
    ldr w7, =0xffff0000
    ldr w8, =0xff00ff00
    b fb_fill_left
fb_bottom:
    ldr w7, =0xff0000ff
    ldr w8, =0xffffffff
fb_fill_left:
    mov w16, #540
fb_left:
    str w7, [x21], #4
    subs w16, w16, #1
    b.ne fb_left
    mov w16, #540
fb_right:
    str w8, [x21], #4
    subs w16, w16, #1
    b.ne fb_right
    subs w6, w6, #1
    b.ne fb_row
#endif
#ifdef MIPI_FB_WINDOW_TEST
    /* Initialize the entire dedicated 8 MiB test aperture, including
     * unused tail, before any non-secure DMA access. */
    mov x8, x21
    ldr w7, =0x10800000
fb_zero_tail:
    cmp x21, x7
    b.hs fb_tail_done
    str wzr, [x21], #4
    b fb_zero_tail
fb_tail_done:
#endif
    /* Clean whole framebuffer to point of coherency; MMU off preflight. */
    mrs x0, ctr_el0
    ubfx x0, x0, #16, #4
    mov x6, #4
    lsl x6, x6, x0
    mov x7, x20
fb_clean:
    dc cvac, x7
    add x7, x7, x6
    cmp x7, x21
    b.lo fb_clean
    dsb sy
    ldr w0, [x20]
    ldr w1, =0xffff0000
    cmp w0, w1
    b.ne fb_refuse
#ifdef MIPI_FB_WINDOW_TEST
    ldr w0, [x8, #-4]
#else
    ldr w0, [x21, #-4]
#endif
    cmn w0, #1
    b.ne fb_refuse
    adr x0, fb_mem_ok
    bl puts
#ifdef MIPI_FB_ROUTE_TEST
    /* Known-good horizontal bars: confirm this boot's backlight/video
     * before switching to memory, without changing any DSI timing. */
    mov w0, #1
    str w0, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, fb_refuse
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #16, fb_refuse
    ldr w25, =0xfec20000
    mov w0, #0x40004
    str w0, [x25]
    dsb sy
    adr x0, fb_baseline
    bl puts
    mov w23, #40
fb_baseline_hold:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, fb_disable
    subs w23, w23, #1
    b.ne fb_baseline_hold
    /* Turn off backlight while reconfiguring overlay. */
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    adr x0, fb_before
    bl puts
    bl fb_snapshot
#endif
#ifdef MIPI_FB_BUS_TEST
    adr x0, fb_bus_banner
    bl puts
    bl fb_bus_snapshot
#endif
#ifdef MIPI_FB_AXI_TEST
    /* Vendor RK3588 VOP2 enable sequence: disable global auto gating.
     * CPU DAIF remains masked; enable only peripheral AXI bus error
     * and VP2 post-buffer-empty status collection. */
    ldr w0, [x24, #8]
    bic w0, w0, #0x80000000
    str w0, [x24, #8]
    dsb sy
    ldr w25, =0xfdd90008
    ldr w1, [x25]
    tbnz w1, #31, fb_bad
    mov w0, #0x20002
    str w0, [x24, #0x84]
    str w0, [x24, #0x94]
    str w0, [x24, #0x80]
    str w0, [x24, #0x90]
    mov w0, #0x100010
    str w0, [x24, #0xc4]
    str w0, [x24, #0xc0]
    dsb sy
    /* Commit routing separately before programming the new window. */
    ldr w0, =0x90000000
    str w0, [x24, #0x600]
    ldr w0, =0x76543012
    str w0, [x24, #0x604]
    ldr w0, [x24, #0x608]
    ldr w1, =0x0300ffff
    bic w0, w0, w1
    ldr w1, =0x02007088
    orr w0, w0, w1
    str w0, [x24, #0x608]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, fb_bad
    adr x0, fb_axi_msg
    bl puts
#endif
    /* Program one opaque layer while all other regions stay disabled. */
    adr x20, fb_regs
    adr x21, fb_regs_end
fb_config:
    ldr w6, [x20], #4
    ldr w7, [x20], #4
    ldr w8, [x20], #4
    add x25, x24, x6
    ldr w0, [x25]
    bic w0, w0, w7
    orr w0, w0, w8
    str w0, [x25]
    cmp x20, x21
    b.lo fb_config
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, fb_disable
    adr x20, fb_regs
    adr x21, fb_regs_end
fb_verify:
    ldr w6, [x20], #4
    ldr w7, [x20], #4
    ldr w8, [x20], #4
    add x25, x24, x6
    ldr w1, [x25]
    and w0, w1, w7
    cmp w0, w8
    b.ne fb_bad
    cmp x20, x21
    b.lo fb_verify
    adr x0, fb_cfg_ok
    bl puts
#ifdef MIPI_FB_WINDOW_TEST
    bl fb_window_open
    cbnz w0, fb_window_failed
    adr x0, fb_window_ok
    bl puts
#endif
#ifdef MIPI_FB_ROUTE_TEST
    /* Clear only documented error flags (CPU IRQs remain masked). */
    mov w0, #0x20002
    str w0, [x24, #0x84]
    str w0, [x24, #0x94]
    mov w0, #0x100010
    str w0, [x24, #0xc4]
    dsb sy
#endif
    ldr w0, [x24, #0x1810]
    orr w0, w0, #1
    str w0, [x24, #0x1810]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, fb_disable
    ldr w25, =0xfdd91810
    ldr w1, [x25]
    tbz w1, #0, fb_bad
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #16, fb_bad
    ldr w25, =0xfec20000
    mov w0, #0x40004
    str w0, [x25]
    dsb sy
    adr x0, fb_show
    bl puts
#ifdef MIPI_FB_ROUTE_TEST
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, fb_disable
    adr x0, fb_active
    bl puts
    bl fb_snapshot
#endif
#ifdef MIPI_FB_AXI_TEST
    /* Record startup status, then clear once to distinguish persistent
     * underflow from a single mode/plane transition. */
    mov w0, #0x100010
    str w0, [x24, #0xc4]
    dsb sy
#endif
    mov w23, #120
fb_hold:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, fb_disable
#ifdef MIPI_FB_AXI_TEST
    ldr w25, =0xfdd90088
    ldr w1, [x25]
    tbnz w1, #1, fb_bad
    ldr w25, =0xfdd90098
    ldr w1, [x25]
    tbnz w1, #1, fb_bad
#endif
    ldr w25, =0xfdd97e04
    ldr w1, [x25]
    cmp w1, #0x18
    /* During DMA idle bit can be clear; reject paging, fault, stall. */
    tst w1, #7
    b.ne fb_bad
    ldr w25, =0xfdd97f04
    ldr w1, [x25]
    tst w1, #7
    b.ne fb_bad
    adr x6, panel_irq_offsets
    mov w7, #8
fb_irq:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, fb_bad
    subs w7, w7, #1
    b.ne fb_irq
    subs w23, w23, #1
    b.ne fb_hold
    adr x0, fb_done
    bl puts
#ifdef MIPI_DDR_APP
    str wzr, [sp, #104] /* framebuffer duration and checks passed */
#endif
#ifdef MIPI_FB_ROUTE_TEST
    adr x0, fb_final
    bl puts
    bl fb_snapshot
#endif
    b fb_disable
fb_bad:
    mov w16, w1
    adr x0, fb_bad_msg
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
fb_disable:
#ifdef MIPI_FB_AXI_TEST
    /* Snapshot even on failure, before clearing status/turning off. */
    adr x0, fb_axi_end
    bl puts
    bl fb_snapshot
#ifdef MIPI_FB_BUS_TEST
    adr x0, fb_bus_end_msg
    bl puts
    bl fb_bus_snapshot
#endif
    mov w0, #0x20000
    str w0, [x24, #0x80]
    str w0, [x24, #0x90]
    mov w0, #0x100000
    str w0, [x24, #0xc0]
    dsb sy
#endif
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    ldr w0, [x24, #0x1810]
    bic w0, w0, #1
    str w0, [x24, #0x1810]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, fb_disable_bad
    ldr w1, [x24, #0x1810]
    tbnz w1, #0, fb_disable_bad
    mov x0, #40
    bl pg_wait_ms
    adr x0, fb_off
    bl puts
#ifdef MIPI_FB_WINDOW_TEST
    bl fb_window_restore
    cbnz w0, fb_window_restore_failed
#endif
    b vid_stop
fb_disable_bad:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, fb_off_bad
    bl puts
#ifdef MIPI_FB_WINDOW_TEST
    /* Fail closed even if the window failed to disable. */
    bl fb_window_restore
    cbnz w0, fb_window_restore_failed
#endif
    b vid_stop
#ifdef MIPI_FB_WINDOW_TEST
fb_window_failed:
    adr x0, fb_window_refused
    bl puts
    b fb_disable
fb_window_restore_failed:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    adr x0, fb_window_restore_bad
    bl puts
    b vid_stop
#endif
fb_refuse:
    adr x0, fb_refused
    bl puts
    b vid_stop
.balign 4
fb_regs:
#ifdef MIPI_FB_ROUTE_TEST
    /* Select VP2 for layer CFG_DONE; match vendor immediate port mux.
     * Eight unique layer IDs; layer0=eSmart0 (2), others disabled.
     * No changes to other windows' enable registers or clocks. */
    .word 0x600,0xd0000004,0x90000000
    .word 0x604,0xffffffff,0x76543012
#else
    .word 0x604,0xf,0x2
#endif
    .word 0x608,0x300ffff,0x2007088
    .word 0x6e8,0xff000000,0x26000000
    .word 0x6f8,0xff,0x17
    .word 0xe30,0xffffffff,0x241000a
    .word 0xe08,0x3,0x0
    .word 0x1800,0x2,0x0
    .word 0x1804,0x8001f1f0,0xb0a0
    .word 0x1808,0x2,0x0
    .word 0x1810,0x70533f,0x0
    .word 0x1830,0x33,0x0
    .word 0x181c,0xffffffff,0x438
    .word 0x1814,0xffffffff,0x10000000
    .word 0x1820,0xffffffff,0x77f0437
    .word 0x1824,0xffffffff,0x77f0437
    .word 0x1828,0xffffffff,0x0
fb_regs_end:
#ifdef MIPI_FB_ROUTE_TEST
.balign 4
fb_snapshot:
    mov x22, x30
    adr x20, fb_snapshot_regs
    adr x21, fb_snapshot_end
fb_snapshot_loop:
    ldr w25, [x20], #4
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    ldr w0, [x25]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    cmp x20, x21
    b.lo fb_snapshot_loop
    ret x22
.balign 4
fb_snapshot_regs:
    .word 0xfdd90000,0xfdd90008,0xfdd90060,0xfdd90068
    .word 0xfdd90080,0xfdd90088,0xfdd90090,0xfdd90098,0xfdd900c0,0xfdd900c8,0xfdd900cc
    .word 0xfdd90600,0xfdd90604,0xfdd90608,0xfdd906e8,0xfdd906f8
    .word 0xfdd91800,0xfdd91804,0xfdd91808,0xfdd91810,0xfdd91814,0xfdd9181c
    .word 0xfdd91820,0xfdd91824,0xfdd91828,0xfdd91830
    .word 0xfdd97e04,0xfdd97f04,0xfde20020,0xfec20070
fb_snapshot_end:
#ifdef MIPI_FB_WINDOW_TEST
/* Cold-only dedicated synthetic framebuffer aperture.
 * ATF RG_MAP_SECURE uses inclusive top MiB, 15-bit base/top.
 * Require the exact stage41 reset policy and equivalent permissions
 * for region0 and region1, including both 16-bit master halves.
 * Move region1 from its redundant 0 MiB range to [264,32768) MiB,
 * then shrink region0 to [0,256) MiB. Keep all master permission
 * words and all region-enable bits unchanged. Never disable firewall.
 * Other masters can access only the deliberately initialized aperture
 * where no secure data may reside. Restore in reverse order.
 * Leaf functions: x0..x8 and x25 scratch, w29 change flag.
 */
.balign 4
fb_window_open:
    ldr w25, =0xfe030000
    ldr w0, [x25, #0xf0]
    mov w1, #0xffff
    cmp w0, w1
    b.ne fb_window_open_bad
    ldr w0, [x25]
    ldr w1, =0xffff0000
    cmp w0, w1
    b.ne fb_window_open_bad
    mov w6, #4
fb_window_regions:
    ldr w0, [x25, x6]
    cbnz w0, fb_window_open_bad
    add w6, w6, #4
    cmp w6, #0x40
    b.lo fb_window_regions
    mov w6, #0x40
fb_window_masters:
    ldr w0, [x25, x6]
    eor w1, w0, w0, lsr #1
    ldr w2, =0x00010001
    tst w1, w2
    b.ne fb_window_open_bad
    add w6, w6, #4
    cmp w6, #0xe8
    b.lo fb_window_masters
    mov w29, #1
    ldr w0, =0x7fff0108
    str w0, [x25, #4]
    dsb sy
    ldr w1, [x25, #4]
    ldr w2, =0x7fff7fff
    and w1, w1, w2
    cmp w1, w0
    b.ne fb_window_open_bad
    /* Preserve the reserved high bit from observed reset value. */
    ldr w0, =0x80ff0000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w1, w1, w2
    ldr w0, =0x00ff0000
    cmp w1, w0
    b.ne fb_window_open_bad
    ldr w1, [x25, #0xf0]
    mov w0, #0xffff
    cmp w1, w0
    b.ne fb_window_open_bad
    mov w0, #0
    ret
fb_window_open_bad:
    mov w0, #1
    ret
fb_window_restore:
    cbz w29, fb_window_restore_ok
    ldr w25, =0xfe030000
    ldr w0, =0xffff0000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    cmp w1, w0
    b.ne fb_window_restore_err
    str wzr, [x25, #4]
    dsb sy
    ldr w1, [x25, #4]
    cbnz w1, fb_window_restore_err
    mov w29, #0
fb_window_restore_ok:
    mov w0, #0
    ret
fb_window_restore_err:
    mov w0, #1
    ret
fb_window_ok: .asciz "[FB-WINDOW] dedicated 8MiB aperture configured; master permissions unchanged\r\n"
fb_window_refused: .asciz "[FB-WINDOW] preflight/readback refused; no DMA enable\r\n"
fb_window_restore_bad: .asciz "[FB-WINDOW] restore readback failed; cold power cycle required\r\n"
.balign 4
#endif
#ifdef MIPI_FB_BUS_TEST
/* Read-only DDR firewall snapshot. ATF defines 16 region words,
 * 42 master words and CON at 0xf0. Do not change permissions.
 * Address printed before each read to localize any abort. */
.balign 4
fb_bus_snapshot:
    mov x22, x30
    ldr w20, =0xfe030000
    ldr w21, =0xfe0300f4
fb_bus_loop:
    mov x0, x20
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    dsb sy
    ldr w0, [x20]
    dsb sy
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    add x20, x20, #4
    /* Skip undocumented 0xe8 and 0xec. */
    and w0, w20, #0xff
    cmp w0, #0xe8
    b.ne fb_bus_next
    add x20, x20, #8
fb_bus_next:
    cmp x20, x21
    b.lo fb_bus_loop
    ret x22
fb_bus_banner: .asciz "[FB-BUS] DDR firewall read-only BEFORE DMA\r\n"
fb_bus_end_msg: .asciz "[FB-BUS] DDR firewall read-only AFTER DMA\r\n"
.balign 4
#endif
#ifdef MIPI_FB_AXI_TEST
fb_axi_msg: .asciz "[FB] AUTO_GATING disabled; AXI status enabled; route committed\r\n"
fb_axi_end: .asciz "[FB] AXI diagnostic end snapshot\r\n"
#endif
fb_baseline: .asciz "[FB] BASELINE horizontal colorbar 2s\r\n"
fb_before: .asciz "[FB] BEFORE overlay configuration\r\n"
fb_active: .asciz "[FB] ACTIVE register snapshot\r\n"
fb_final: .asciz "[FB] FINAL active register snapshot\r\n"
.balign 4
#endif
#ifdef MIPI_C_DRAW_TEST
fb_c_draw_ok: .asciz "[C-DRAW] ARGB8888 rectangles rendered\r\n"
#endif
fb_banner: .asciz "[FB] ESMART0 DDR framebuffer 1080x1920 at 10000000\r\n"
fb_mem_ok: .asciz "[FB] CPU fill and cache clean PASS\r\n"
fb_cfg_ok: .asciz "[FB] ESMART0 register readback PASS\r\n"
fb_show: .asciz "[FB] DMA ENABLED; observe four color quadrants 6s\r\n"
fb_done: .asciz "[FB] 6s completed; DSI IRQ/MMU fault checks PASS\r\n"
fb_off: .asciz "[FB] region disabled; GPIO OFF\r\n"
fb_off_bad: .asciz "[FB] region disable not confirmed; power cycle required\r\n"
fb_refused: .asciz "[FB] cold preflight or memory check refused\r\n"
fb_bad_msg: .asciz "[FB] FAIL "
.balign 4
#endif
#ifdef MIPI_PWM_OUTPUT_TEST
.balign 4
/* Known-good horizontal colorbar, no framebuffer or firewall changes.
 * PWM0 normal polarity at nominal xin24m / 600 = 40kHz.
 * The counter readback is informational; verify the actual pad output. */
pwm_output_test:
    mov w0, #1
    str w0, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x25, x24
    mov w26, #4
    mov w28, #0
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
    cbnz w0, pwm_output_gpio_off
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #16, pwm_output_gpio_off
    ldr w25, =0xfd5f8020
    ldr w1, [x25]
    tst w1, #0xf00
    b.ne pwm_output_gpio_off
    ldr w25, =0xfec20000
    mov w0, #0x40004
    str w0, [x25]
    dsb sy
    adr x0, pwm_output_baseline
    bl puts
    mov w23, #40
pwm_output_baseline_hold:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, pwm_output_gpio_off
    subs w23, w23, #1
    b.ne pwm_output_baseline_hold
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd7f0804
    ldr w0, =0x30000000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0x3000
    b.ne pwm_output_gpio_off
    ldr w25, =0xfd7f0a04
    ldr w1, [x25]
    tst w1, #0x3000
    b.ne pwm_output_gpio_off
    ldr w25, =0xfd8b000c
    mov w7, #4
pwm_output_check:
    ldr w1, [x25]
    tbnz w1, #0, pwm_output_gpio_off
    add x25, x25, #0x10
    subs w7, w7, #1
    b.ne pwm_output_check
    ldr w25, =0xfd7f0308
    ldr w0, =0x06000400
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w1, w1, #0x600
    cmp w1, #0x400
    b.ne pwm_output_gpio_off
    ldr w25, =0xfd8b0000
    mov w0, #0x48
    str w0, [x25, #0xc]
    mov w0, #600
    str w0, [x25, #4]
    mov w0, #150
    str w0, [x25, #8]
    mov w0, #8
    str w0, [x25, #0xc]
    dsb sy
    mov x0, #1
    bl pg_wait_ms
    cbnz w0, pwm_output_off
    ldr w25, =0xfd8b0000
    mov w0, #0xb
    str w0, [x25, #0xc]
    dsb sy
    ldr w1, [x25, #0xc]
    cmp w1, #0xb
    b.ne pwm_output_off
    ldr w1, [x25, #4]
    cmp w1, #600
    b.ne pwm_output_off
    ldr w1, [x25, #8]
    cmp w1, #150
    b.ne pwm_output_off
    /* Do not reject a zero counter: output is independently observable. */
    ldr w16, [x25]
    adr x0, pwm_output_counter
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    ldr w25, =0xfd5f8020
    movz w0, #0x0b00
    movk w0, #0x0f00, lsl #16
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w1, w1, #0xf00
    cmp w1, #0xb00
    b.ne pwm_output_off
    adr x0, pwm_output_25
    bl puts
    mov w23, #80
pwm_output_hold25:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, pwm_output_off
    subs w23, w23, #1
    b.ne pwm_output_hold25
    ldr w25, =0xfd8b0000
    mov w0, #0x4b
    str w0, [x25, #0xc]
    mov w0, #450
    str w0, [x25, #8]
    mov w0, #0xb
    str w0, [x25, #0xc]
    dsb sy
    ldr w1, [x25, #8]
    cmp w1, #450
    b.ne pwm_output_off
    adr x0, pwm_output_75
    bl puts
    mov w23, #80
pwm_output_hold75:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, pwm_output_off
    subs w23, w23, #1
    b.ne pwm_output_hold75
    adr x0, pwm_output_done
    bl puts
pwm_output_off:
    /* Disconnect peripheral output before disabling PWM. */
    ldr w25, =0xfd5f8020
    mov w0, #0x0f000000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfd8b000c
    mov w0, #8
    str w0, [x25]
    dsb sy
pwm_output_gpio_off:
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    adr x0, pwm_output_end
    bl puts
    b vid_stop
pwm_output_baseline: .asciz "[PWM] GPIO full brightness 2s\r\n"
pwm_output_counter: .asciz "[PWM] counter sample (informational) = "
pwm_output_25: .asciz "[PWM] 40kHz nominal, 25 percent 4s\r\n"
pwm_output_75: .asciz "[PWM] 40kHz nominal, 75 percent 4s\r\n"
pwm_output_done: .asciz "[PWM] duty test completed; optical result required\r\n"
pwm_output_end: .asciz "[PWM] backlight off requested\r\n"
.balign 4
#endif
ipi_latched_msg: .asciz "[IPI] active VP2 colorbar latched\r\n"
ipi_show_msg: .asciz "[IPI] GPIO ON; vertical bars 5s\r\n"
ipi_show2_msg: .asciz "[IPI] horizontal bars 5s\r\n"
ipi_off_msg: .asciz "[IPI] GPIO OFF\r\n"
.balign 4
ipi_debug_regs: .word 0xfdd90000,0xfdd90028,0xfdd9002c,0xfdd90030,0xfdd90068
    .word 0xfdd90600,0xfdd90608,0xfdd906e8,0xfdd90e00,0xfdd90e08,0xfdd90e0c,0xfdd90e30,0xfdd90e3c
    .word 0xfd5a4000,0xfde2001c,0xfde20020,0xfde20104,0xfde20134,0xfde2020c,0xfde20300,0xfde20344,0xfde20430,0xfde20440
ipi_debug_end:
#endif
vid_fail:
    mov w16, w1
    adr x0, vid_bad
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
vid_stop:
#ifdef MIPI_ORDERED_STOP_TEST
    /* Vendor video-mode disable keeps the CRTC scanning until DSI
     * has changed mode. Stopping VP2 first can strand an IPI frame. */
    adr x0, vid_order_msg
    bl puts
#else
    /* Standby and disconnect before powering off Host/PHY. */
    ldr w0, [x24, #0xe00]
    orr w0, w0, #0x80000000
    str w0, [x24, #0xe00]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x0, #20
    bl pg_wait_ms
#endif
    /* Vendor dw_mipi_dsi2_disable(): clear max pixel packet before CMD.
     * Keep interface connected until the command-mode transition. */
    str wzr, [x17, #0x344]
    dsb sy
    mov w0, #2
    str w0, [x17, #0x18]
    dsb sy
    add x25, x17, #0x1c
    mov w26, #7
    mov w28, #2
#ifdef MIPI_ORDERED_STOP_TEST
    /* 80 ms maximum timer budget; strict equality, not mode & 2. */
    lsl x27, x27, #3
    bl pmu_poll
    lsr x27, x27, #3
#else
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
#endif
    cbnz w0, vid_stop_timeout
#ifdef MIPI_ORDERED_STOP_TEST
    adr x0, vid_order_cmd
    bl puts
    /* Now stop scanout; CMD mode no longer consumes IPI pixels. */
    ldr w0, [x24, #0xe00]
    orr w0, w0, #0x80000000
    str w0, [x24, #0xe00]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x0, #20
    bl pg_wait_ms
#endif
    str wzr, [x24, #0x28]
    str wzr, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov w0, #0x100000
    str w0, [x17, #0x20c]
    ldr w0, [x17, #0x104]
    orr w0, w0, #1
    str w0, [x17, #0x104]
    dsb sy
    adr x0, vid_stop_ok
    bl puts
    mov w22, #19
    b panel_read_resume
vid_stop_timeout:
#ifdef MIPI_DDR_APP
    mov w0, #1
    str w0, [sp, #104]
#endif
    mov w16, w1
    adr x0, vid_stop_bad
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
#ifdef MIPI_ORDERED_STOP_TEST
    /* A failed transition is not a CMD-mode success. Force safe
     * shutdown without sending DCS commands in the wrong mode. */
    ldr w0, [x24, #0xe00]
    orr w0, w0, #0x80000000
    str w0, [x24, #0xe00]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    mov x0, #20
    bl pg_wait_ms
#endif
    str wzr, [x24, #0x28]
    str wzr, [x24, #0xe08]
    ldr w0, =0x48004
    str w0, [x24]
    dsb sy
    b host_stop
#ifdef MIPI_BACKLIGHT_TEST
.balign 4
/* PWM0 v3, 24MHz, period=600, duty=150 (40kHz, 25%).
 * GPIO1_A2 remains low until PWM configuration readback succeeds.
 * Check PWM0..3 not running before changing the shared clock selector.
 * No window DMA, no GPIO power changes, no flash. */
#ifdef MIPI_BACKLIGHT_DIAG
.balign 4
bl_command_gpio:
    ldr w25, =0xfd5f8020
    ldr w1, [x25]
    tst w1, #0xf00
    b.ne bl_command_skip
    ldr w25, =0xfec20008
    ldr w1, [x25]
    tbz w1, #2, bl_command_skip
    ldr w25, =0xfec20070
    ldr w1, [x25]
    ldr w0, =0x10004
    and w0, w0, w1
    cmp w0, #0x10000
    b.ne bl_command_skip
    ldr w25, =0xfec20000
    ldr w0, =0x00040004
    str w0, [x25]
    dsb sy
    adr x0, bl_command_msg
    bl puts
    mov w23, #60
bl_command_hold:
    ldr w25, =0xfec20070
    ldr w1, [x25]
    ldr w0, =0x10004
    and w1, w1, w0
    cmp w1, w0
    b.ne bl_command_off
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, bl_command_off
    subs w23, w23, #1
    b.ne bl_command_hold
bl_command_off:
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    adr x0, bl_command_off_msg
    bl puts
    mov w22, #19
    b bl_command_resume
bl_command_skip:
    adr x0, bl_command_skip_msg
    bl puts
    b host_stop
bl_command_msg: .asciz "[BACKLIGHT-A] COMMAND MODE GPIO HIGH 3s; observe backlight\r\n"
bl_command_off_msg: .asciz "[BACKLIGHT-A] GPIO LOW; starting video\r\n"
bl_command_skip_msg: .asciz "[BACKLIGHT-A] GPIO preflight refused\r\n"
.balign 4
#endif
bl_test:
    adr x0, bl_banner
    bl puts
#ifdef MIPI_BACKLIGHT_DIAG
    /* Confirm the already configured GPIO mode and direction before
     * driving the vendor PWM input continuously high (100% duty).
     * This is an optical isolation test, not a PWM configuration. */
    ldr w25, =0xfd5f8020
    ldr w1, [x25]
    tst w1, #0xf00
    b.ne bl_refuse
    ldr w25, =0xfec20008
    ldr w1, [x25]
    tbz w1, #2, bl_refuse
    ldr w25, =0xfec20070
    ldr w1, [x25]
    ldr w0, =0x10004
    and w0, w0, w1
    cmp w0, #0x10000
    b.ne bl_refuse
    ldr w25, =0xfec20000
    ldr w0, =0x00040004
    str w0, [x25]
    dsb sy
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbz w1, #2, bl_gpio_bad
    adr x0, bl_gpio_on
    bl puts
    mov w23, #60
bl_gpio_hold:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, bl_gpio_bad
    subs w23, w23, #1
    b.ne bl_gpio_hold
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbnz w1, #2, bl_gpio_bad
    adr x0, bl_gpio_off
    bl puts
    mov x0, #500
    bl pg_wait_ms
    cbnz w0, vid_stop
#endif
    ldr w25, =0xfd7f0804
    ldr w0, =0x30000000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0x3000
    b.ne bl_refuse
#ifdef MIPI_BACKLIGHT_DIAG
    /* Both peripheral and functional PWM reset must be deasserted. */
    ldr w25, =0xfd7f0a04
    ldr w1, [x25]
    tst w1, #0x3000
    b.ne bl_refuse
#endif
    ldr w25, =0xfd8b000c
    mov w7, #4
bl_check_pwm:
    ldr w1, [x25]
    tbnz w1, #0, bl_refuse
    add x25, x25, #0x10
    subs w7, w7, #1
    b.ne bl_check_pwm
    ldr w25, =0xfd7f0308
#ifdef MIPI_BACKLIGHT_DIAG
    /* Select nominal 100MHz PMU parent instead of the failed 24MHz.
     * No shared parent rate or gate changes. */
    ldr w0, =0x06000000
#else
    ldr w0, =0x06000400
#endif
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w0, w1, #0x600
#ifdef MIPI_BACKLIGHT_DIAG
    cmp w0, #0
#else
    cmp w0, #0x400
#endif
    b.ne bl_refuse
    ldr w25, =0xfd8b0000
#ifdef MIPI_BACKLIGHT_DIAG
    /* Follow vendor PWM v3 lock, program period/duty, unlock, enable. */
    mov w0, #0x48
#else
    mov w0, #0xa
#endif
    str w0, [x25, #0xc]
#ifdef MIPI_BACKLIGHT_DIAG
    mov w0, #2500
#else
    mov w0, #600
#endif
    str w0, [x25, #4]
#ifdef MIPI_BACKLIGHT_DIAG
    mov w0, #1875
#else
    mov w0, #150
#endif
    str w0, [x25, #8]
    dsb sy
    ldr w1, [x25, #4]
#ifdef MIPI_BACKLIGHT_DIAG
    cmp w1, #2500
#else
    cmp w1, #600
#endif
    b.ne bl_refuse
    ldr w1, [x25, #8]
#ifdef MIPI_BACKLIGHT_DIAG
    cmp w1, #1875
#else
    cmp w1, #150
#endif
    b.ne bl_refuse
#ifdef MIPI_BACKLIGHT_DIAG
    mov w0, #8
    str w0, [x25, #0xc]
    dsb sy
    mov x0, #1
    bl pg_wait_ms
    cbnz w0, bl_refuse
    ldr w25, =0xfd8b0000
#endif
    mov w0, #0xb
    str w0, [x25, #0xc]
    dsb sy
    ldr w1, [x25, #0xc]
    cmp w1, #0xb
    b.ne bl_off
#ifdef MIPI_BACKLIGHT_DIAG
    /* Counter register offset 0: prove actual clock activity before mux. */
    ldr w6, [x25]
    mov w7, #0x10000
bl_counter_loop:
    ldr w1, [x25]
    cmp w1, w6
    b.ne bl_counter_ok
    subs w7, w7, #1
    b.ne bl_counter_loop
    mov w16, w1
    adr x0, bl_counter_bad
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    /* Snapshot root gates, selector, reset and PWM registers. */
    adr x20, bl_debug_regs
    adr x21, bl_debug_end
bl_debug_loop:
    ldr w25, [x20], #4
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    ldr w0, [x25]
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    cmp x20, x21
    b.lo bl_debug_loop
    b bl_off
bl_counter_ok:
    mov w16, w1
    adr x0, bl_counter_msg
    bl puts
    mov w0, w6
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
#endif
    /* PWM0 M2 mux GPIO1_A2 function 11. */
    ldr w25, =0xfd5f8020
    ldr w0, =0x0f000b00
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    and w0, w1, #0xf00
    cmp w0, #0xb00
    b.ne bl_off
#ifdef MIPI_BACKLIGHT_DIAG
    /* Sample GPIO external input after mux: informational only, the
     * GPIO input path may not reflect peripheral output on all pads. */
    ldr w25, =0xfec20070
    mov w6, #0
    mov w7, #0x1000
bl_pin_sample:
    ldr w1, [x25]
    tbz w1, #2, bl_sample_low
    orr w6, w6, #2
    b bl_sample_next
bl_sample_low:
    orr w6, w6, #1
bl_sample_next:
    cmp w6, #3
    b.eq bl_pin_done
    subs w7, w7, #1
    b.ne bl_pin_sample
bl_pin_done:
    adr x0, bl_pin_msg
    bl puts
    mov w0, w6
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
#endif
    adr x0, bl_on_msg
    bl puts
    mov w23, #100
bl_hold:
    mov x0, #50
    bl pg_wait_ms
    cbnz w0, bl_off
    /* Abort immediately if any DSI interrupt status is asserted. */
    adr x6, panel_irq_offsets
    mov w7, #8
bl_irq:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, bl_fault
    subs w7, w7, #1
    b.ne bl_irq
    subs w23, w23, #1
    b.ne bl_hold
    adr x0, bl_hold_ok
    bl puts
    b bl_off
bl_fault:
    mov w16, w1
    adr x0, bl_fault_msg
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
bl_off:
    /* Return mux to already configured low GPIO before disabling PWM. */
    ldr w25, =0xfd5f8020
    mov w0, #0x0f000000
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tst w1, #0xf00
    b.ne bl_off_bad
    ldr w25, =0xfd8b000c
    mov w0, #0xa
    str w0, [x25]
    dsb sy
    ldr w1, [x25]
    tbnz w1, #0, bl_off_bad
    ldr w25, =0xfec20070
    ldr w1, [x25]
    tbnz w1, #2, bl_off_bad
    adr x0, bl_off_msg
    bl puts
    b vid_stop
bl_off_bad:
    /* Best effort PWM disable even if mux restore failed. */
    ldr w25, =0xfd8b000c
    mov w0, #0xa
    str w0, [x25]
    dsb sy
    adr x0, bl_off_bad_msg
    bl puts
    b vid_stop
bl_refuse:
    mov w16, w1
    adr x0, bl_refuse_msg
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b vid_stop
#ifdef MIPI_BACKLIGHT_DIAG
.balign 4
bl_gpio_bad:
    ldr w25, =0xfec20000
    mov w0, #0x40000
    str w0, [x25]
    dsb sy
    adr x0, bl_gpio_bad_msg
    bl puts
    b vid_stop
bl_gpio_on: .asciz "[BACKLIGHT-DIAG] VIDEO MODE GPIO HIGH 3s; OBSERVE SCREEN NOW\r\n"
bl_gpio_off: .asciz "[BACKLIGHT-DIAG] GPIO LOW; next PWM test\r\n"
bl_gpio_bad_msg: .asciz "[BACKLIGHT-DIAG] GPIO test failed; forced low\r\n"
bl_counter_bad: .asciz "[BACKLIGHT-DIAG] PWM COUNTER NOT CHANGING: "
.balign 4
bl_debug_regs: .word 0xfd7f0800,0xfd7f0804,0xfd7f0814,0xfd7f0300,0xfd7f0308,0xfd7f0a04
    .word 0xfd8b0000,0xfd8b0004,0xfd8b0008,0xfd8b000c,0xfd8b005c
bl_debug_end:
bl_counter_msg: .asciz "[BACKLIGHT-DIAG] PWM COUNTER CHANGES "
bl_pin_msg: .asciz "[BACKLIGHT-DIAG] GPIO pad sample mask (1=low,2=high): "
.balign 4
#endif
#ifdef MIPI_BACKLIGHT_DIAG
bl_banner: .asciz "[BACKLIGHT] GPIO 3s then PWM0 nominal 100MHz parent, 40kHz 75 percent 5s\r\n"
#else
bl_banner: .asciz "[BACKLIGHT] PWM0 40kHz 25 percent, 5s colorbar test\r\n"
#endif
bl_on_msg: .asciz "[BACKLIGHT] ON; OBSERVE SCREEN NOW\r\n"
bl_hold_ok: .asciz "[BACKLIGHT] 5s completed; DSI IRQ STATUS ZERO\r\n"
bl_off_msg: .asciz "[BACKLIGHT] OFF; GPIO low readback PASS\r\n"
bl_off_bad_msg: .asciz "[BACKLIGHT] OFF readback FAILED; power cycle\r\n"
bl_refuse_msg: .asciz "[BACKLIGHT] REFUSED "
bl_fault_msg: .asciz "[BACKLIGHT] DSI IRQ "
.balign 4
#endif
vid_refuse:
    mov w16, w1
    adr x0, vid_refused
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b panel_read_resume
.balign 4
vid_vop_regs:
    .word 0xe00,0x80000000
    .word 0xe0c,0x5
    .word 0xe04,0x0
#ifdef MIPI_IPI_TEST
    .word 0xe08,0x0
    .word 0xe30,0x0251000a
    .word 0xe3c,0x10001000
#else
    .word 0xe08,0x3
#endif
    .word 0xe2c,0x0
    .word 0xe34,0x1e0456
    .word 0xe38,0x190799
    .word 0xe40,0x0
    .word 0xe48,0x460000a
    .word 0xe4c,0x1e0456
    .word 0xe50,0x7a30005
    .word 0xe54,0x190799
vid_vop_end:
vid_dsi_regs:
    .word 0x134,0x1d174
    .word 0x300,0x50
    .word 0x344,0x438
    .word 0x304,0x48ba3
    .word 0x30c,0x91746
    .word 0x314,0x1eae8ba
    .word 0x31c,0x1fd1746
    .word 0x324,0x5
    .word 0x32c,0x14
    .word 0x334,0x780
    .word 0x33c,0xa
    .word 0x20c,0x2
vid_dsi_end:
vid_banner: .asciz "[VIDEO] VP2 hardware colorbar, no DMA/backlight\r\n"
vid_pending: .asciz "[VIDEO] pre-latch CFG_DONE / DSP_CTRL:\r\n"
vid_latched: .asciz "[VIDEO] VP2 CFG_DONE cleared with interface disabled\r\n"
vid_clock_ok: .asciz "[VIDEO] DCLK GPLL/9 66MHz, IPI 33MHz\r\n"
vid_cfg_ok: .asciz "[VIDEO] VP2 timing readback PASS; DSI IPI configured\r\n"
vid_mode_ok: .asciz "[VIDEO] DSI VIDEO_MODE PASS\r\n"
vid_scan_ok: .asciz "[VIDEO] TWO VP2 LINE FLAG EVENTS PASS\r\n"
vid_irq_ok: .asciz "[VIDEO] DSI IRQ STATUS ZERO\r\n"
#ifdef MIPI_ORDERED_STOP_TEST
vid_order_msg: .asciz "[STOP] request CMD while VP2 still scanning\r\n"
vid_order_cmd: .asciz "[STOP] MODE_STATUS == 2; stopping VP2\r\n"
#endif
vid_stop_bad: .asciz "[VIDEO] COMMAND_MODE restore timeout, status="
vid_stop_ok: .asciz "[VIDEO] VP2 standby, DSI command mode restored\r\n"
vid_bad: .asciz "[VIDEO] FAIL "
vid_refused: .asciz "[VIDEO] PREFLIGHT REFUSED "
.balign 4
#endif
#ifdef MIPI_PANEL_READ_TEST
.balign 4
/* DCS GET_POWER_MODE (0x0a), LP and BTA; max return size one byte.
 * No retry, no further packets on timeout/unexpected reply; shut down. */
panel_read_power:
    adr x0, pr_banner
    bl puts
    add x25, x17, #0x20
    mov w26, #0x70000
    mov w28, #0
    bl pmu_poll
    cbnz w0, pr_timeout
    ldr w0, =0x01000137
    str w0, [x17, #0x2c0]
    dsb sy
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    bl pmu_poll
    cbnz w0, pr_timeout
    ldr w0, =0x01000a06
    str w0, [x17, #0x2c0]
    dsb sy
    /* Vendor drains CRI first, then waits for received data. */
    add x25, x17, #0x20
    mov w26, #0x30000
    mov w28, #0
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
    cbnz w0, pr_timeout
    mov w26, #0x40000
    mov w28, #0x40000
    lsl x27, x27, #1
    bl pmu_poll
    lsr x27, x27, #1
    cbnz w0, pr_timeout
    ldr w16, [x17, #0x2c8]
    adr x0, pr_header
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    /* DCS one-byte reply: DT 0x21 short or DT 0x1c long WC=1.
     * Require VC0. Do not drain an unexpected length blindly. */
    and w0, w16, #0xff
    cmp w0, #0x21
    b.eq pr_short
    cmp w0, #0x1c
    b.ne pr_unexpected
    ubfx w0, w16, #8, #16
    cmp w0, #1
    b.ne pr_unexpected
    ldr w16, [x17, #0x2cc]
    dsb sy
    adr x0, pr_payload
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    and w16, w16, #0xff
    b pr_print_value
pr_short:
    ubfx w16, w16, #8, #8
pr_print_value:
    adr x0, pr_value
    bl puts
    mov w0, w16
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
    adr x6, panel_irq_offsets
    mov w7, #8
pr_irq_loop:
    ldr w8, [x6], #4
    add x25, x17, x8
    ldr w1, [x25]
    cbnz w1, pr_timeout
    subs w7, w7, #1
    b.ne pr_irq_loop
    add x25, x17, #0x20
    mov w26, #0x70000
    mov w28, #0
    bl pmu_poll
    cbnz w0, pr_timeout
    adr x0, pr_ok
    bl puts
#ifdef MIPI_BACKLIGHT_DIAG
    /* Isolate backlight from VP2/video before the next stage. */
    b bl_command_gpio
bl_command_resume:
#endif
#ifdef MIPI_VIDEO_TEST
    b video_test
#else
    b panel_read_resume
#endif
pr_unexpected:
    adr x0, pr_bad_type
    bl puts
    b host_stop
pr_timeout:
    mov w16, w1
    adr x0, pr_bad
    bl puts
    mov x0, x25
    mov w1, #8
    bl hex
    adr x0, equals
    bl puts
    mov w0, w16
    mov w1, #8
    bl hex
    adr x0, newline
    bl puts
    b host_stop
pr_banner: .asciz "[PANEL-READ] set max return size 1; DCS GET_POWER_MODE 0A\r\n"
pr_header: .asciz "[PANEL-READ] RX HDR = "
pr_payload: .asciz "[PANEL-READ] RX PLD = "
pr_value: .asciz "[PANEL-READ] POWER MODE = "
pr_ok: .asciz "[PANEL-READ] DCS RESPONSE PASS; IRQ STATUS ZERO\r\n"
pr_bad_type: .asciz "[PANEL-READ] UNEXPECTED RESPONSE TYPE/VC/WC; no further commands\r\n"
pr_bad: .asciz "[PANEL-READ] TIMEOUT/IRQ "
.balign 4
#endif
.balign 4
panel_irq_offsets: .word 0x14,0x400,0x410,0x420,0x430,0x440,0x450,0x460
panel_send_msg: .asciz "[PANEL-INIT] send vendor EBF410125 sequence; backlight OFF\r\n"
panel_packet_msg: .asciz "[PANEL-INIT] packet 0x"
panel_init_ok: .asciz "[PANEL-INIT] ALL 19 INIT PACKETS CRI COMPLETE\r\n"
panel_exit_ok: .asciz "[PANEL-INIT] EXIT PACKETS COMPLETE\r\n"
panel_bad: .asciz "[PANEL-INIT] FAILED at packet 0x"
#include "panel_ebf410125.inc"
#endif
host_cfg_msg: .asciz "[DSI-HOST] reset and manual config; SYS99MHz, IPI nominal32.844MHz\r\n"
host_cfg_ok: .asciz "[DSI-HOST] PHY mode/clock readback PASS\r\n"
host_start_msg: .asciz "[DSI-HOST] power up and request COMMAND_MODE\r\n"
host_ok_msg: .asciz "[DSI-HOST] COMMAND_MODE PASS; CRI idle\r\n"
host_pre_bad: .asciz "[DSI-HOST] PREPARE FAILED; power cycle\r\n"
host_fail_msg: .asciz "[DSI-HOST] MODE/CRI TIMEOUT "
host_status_msg: .asciz "[DSI-HOST] status before shutdown\r\n"
 #if defined(MIPI_TX_TEST) || defined(MIPI_PANEL_INIT_TEST)
host_off_msg: .asciz "[DSI-HOST] powered off after packet diagnostic\r\n"
#else
host_off_msg: .asciz "[DSI-HOST] powered off; no packet sent\r\n"
#endif
host_off_bad: .asciz "[DSI-HOST] POWER OFF readback FAILED\r\n"
.balign 4
host_regs:
    .word 0xfde2000c,0xfde20010,0xfde20018,0xfde2001c,0xfde20020
    .word 0xfde20024,0xfde20100,0xfde20104,0xfde2010c,0xfde20114
    .word 0xfde20134,0xfde2013c,0xfde20200,0xfde20204
    .word 0xfde20014,0xfde20400,0xfde20410,0xfde20420,0xfde20440,0xfde20460
host_regs_end:
#endif
lane_cfg_msg: .asciz "[PHY-LANE] configure vendor 960Mbps timing\r\n"
lane_enable_msg: .asciz "[PHY-LANE] enable clock + 4 data lanes, release master reset\r\n"
lane_check_msg: .asciz "[PHY-LANE] poll PHY_ENABLE and PHY_READY\r\n"
lane_ok_msg: .asciz "[PHY-LANE] ALL 5 LANES READY; PLL LOCKED\r\n"
lane_fail_msg: .asciz "[PHY-LANE] READY/RESET TIMEOUT "
lane_off_msg: .asciz "[PHY-LANE] lane enables cleared; master reset asserted\r\n"
.balign 4
#endif
pll_banner: .asciz "[PHY-PLL] DCPHY0 isolated 960Mbps PLL test\r\n"
pll_reset: .asciz "[PHY-PLL] MASTER reset assert\r\n"
pll_cfg: .asciz "[PHY-PLL] BIAS and P=1 M=80 S=2 K=0\r\n"
pll_enable: .asciz "[PHY-PLL] PLL enable, poll lock\r\n"
pll_ok: .asciz "[PHY-PLL] LOCK PASS\r\n"
pll_bad: .asciz "[PHY-PLL] LOCK TIMEOUT\r\n"
#ifdef MIPI_LANE_TEST
pll_done: .asciz "[PHY-PLL] PLL disabled; master held in reset\r\n"
#else
pll_done: .asciz "[PHY-PLL] PLL disabled; master held in reset; lanes not enabled\r\n"
#endif
.balign 4
#endif
probe_refuse:
    adr x0, probe_bad
    bl puts
    mov w0, w23
    mov w1, #2
    bl hex
    adr x0, newline
    bl puts
    b pmu_after
probe_banner: .asciz "[REG-PROBE] preflight\r\n"
probe_clock: .asciz "[REG-PROBE] DSI0/1 SYS GPLL/6 99MHz\r\n"
probe_read: .asciz "[REG-PROBE] begin internal reads\r\n"
probe_ok: .asciz "[REG-PROBE] ALL READS COMPLETE\r\n"
probe_bad: .asciz "[REG-PROBE] REFUSED check=0x"
.balign 4
probe_regs:
    /* VOP version, interface, VP controls, dual MMU status. */
    .word 0xfdd90004,0xfdd90028,0xfdd9002c,0xfdd90030,0xfdd90060
    .word 0xfdd90c00,0xfdd90d00,0xfdd90e00,0xfdd90f00
    .word 0xfdd97e04,0xfdd97f04
    /* DSI power/reset/mode/core/PHY configuration; avoid FIFO reads. */
    .word 0xfde2000c,0xfde20010,0xfde20018,0xfde2001c,0xfde20020
    .word 0xfde20100,0xfde20104
    .word 0xfde3000c,0xfde30010,0xfde30018,0xfde3001c,0xfde30020
    .word 0xfde30100,0xfde30104
    /* GRF and DCPHY bias/PLL configuration/status. */
    .word 0xfd5a4000,0xfd5a4004,0xfd5e8000,0xfd5ec000
    .word 0xfeda0000,0xfeda0100,0xfeda0104,0xfeda0108,0xfeda0140
    .word 0xfedb0000,0xfedb0100,0xfedb0104,0xfedb0108,0xfedb0140
probe_regs_end:
#endif
pmu_banner: .asciz "[PMU-TEST] cold-only preflight\r\n"
pmu_clock: .asciz "[PMU-TEST] ACLK GPLL/3 198MHz\r\n"
pmu_power: .asciz "[PMU-TEST] POWER request\r\n"
pmu_mem: .asciz "[PMU-TEST] MEMORY wait\r\n"
pmu_idle: .asciz "[PMU-TEST] IDLE release\r\n"
pmu_ok: .asciz "[PMU-TEST] repair, memory and idle polls PASS\r\n"
pmu_bad: .asciz "[PMU-TEST] REFUSED; no writes; check=0x"
pmu_fail: .asciz "[PMU-TEST] TIMEOUT "
pmu_after_msg: .asciz "[PMU-TEST] final snapshot\r\n"
.balign 4
.ltorg
#endif
banner: .asciz "\r\n[MIPI-CODE472] PC=0x"
elmsg: .asciz " EL="
newline: .asciz "\r\n"
equals: .asciz " = "
#ifdef MIPI_PMU_TEST
#ifdef MIPI_DDR_APP
done: .asciz "[mipi] diagnostic end; returning to resident loader; cold display preflight required for next run\r\n"
#else
done: .asciz "[PMU-TEST] END; power cycle to recover\r\n"
#endif
#else
done: .asciz "[MIPI-CODE472] END; no display writes\r\n"
#endif
digits: .ascii "0123456789abcdef"
.balign 4
regs:
    .word 0xfd8d8150,0xfd8d8290,0xfd8d81f8
    .word 0xfd8d810c,0xfd8d8118,0xfd8d8120
    .word 0xfd7c08d4,0xfd7c08d0,0xfd7c0804
    .word 0xfd7c080c,0xfd7c0810,0xfd7f0810,0xfd7f0338
    .word 0xfd7c04c8,0xfd7c04cc,0xfd7c0ad4
    .word 0xfd7c0a0c,0xfd7c0a10,0xfd7f0a10
    /* VOP memory chain and PLL mode/M/P/S/K/lock snapshots. */
    .word 0xfd8d81f0,0xfd7c0280
    .word 0xfd7c01c0,0xfd7c01c4,0xfd7c01c8,0xfd7c01d8
    .word 0xfd7c01a0,0xfd7c01a4,0xfd7c01a8,0xfd7c01b8
    .word 0xfd7c0160,0xfd7c0164,0xfd7c0168,0xfd7c0178
    .word 0xfd7c0180,0xfd7c0184,0xfd7c0188,0xfd7c0198
#ifdef MIPI_PMU_TEST
    .word 0xfd7c04b8,0xfd8d81a4
#endif
regs_end:
