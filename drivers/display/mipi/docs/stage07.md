# Stage 07: Rockchip clock/reset mapping and PMU preflight

Primary U-Boot next-dev sources:
- arch/arm/include/asm/arch-rockchip/cru_rk3588.h blob 0449a6f39e607102290651fd004ac4d404ff3a4b
- drivers/clk/rockchip/clk_rk3588.c blob aa2e50bf19b6e04212fcc73411bd29e1de9e2d8f, DSI clock getter at 1229ff: PLL mux GPLL/CPLL/V0PLL/SPLL, divisor field+1.
- include/dt-bindings/clock/rk3588-cru.h blob 87f35d8da584d46951cf2270b225b752609d94f9
- drivers/reset/reset-rockchip.c blob ee8b41bb0a8589fc1a226cc394ce023614a5d209, register address CRU+0xa00+4*(ID/16), bit ID%16; high-word write mask.
- arch/arm/dts/rk3588s.dtsi blob 6df19e8a200469b175b92cc2bb89cc108eac5405 confirms CRU and PMU base and PD_VOP. The checked U-Boot DTS lacks the actual DSI/PHY nodes; use Linux DTS as cross-reference. U-Boot power-domain driver path not found; do not claim cold PMU sequence has been ported.

Cross-check sources:
- https://codebrowser.dev/linux/linux/drivers/clk/rockchip/rst-rk3588.c.html (PMU1CRU reset bank 4 bits 3..6)
- https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/c5c7a47af8d93059f45b6f656a5115e020dec477/drivers/clk/rockchip/clk-rk3588.c (gate/mux definitions)
- https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/ca58a3dde621067333f481547db4afc587d7708a/arch/arm64/boot/dts/rockchip/rk3588-base.dtsi (DSI/PHY bindings)
- https://android.googlesource.com/kernel/common/+/bba920e6f803138587248079de47ad3464a396f6/drivers/pmdomain/rockchip/pm-domains.c (VOP gate offset+4 bit1, repair bit16 active high, memory bit25 active low, bus idle bits13/14)

The read-only preflight evaluates PMU repair/memory/idle, root/host/PHY clocks, exact 24MHz shared PHY reference and DSI system clock (requires exact 20MHz escape clock for initial implementation), and reset status. Never changes shared USB3 PHY reference clock, system PLLs, DDR, flash, or other hardware. Externally verified PLL rates required. Return 0 means snapshot obtained, NOT board ready. Blockers must be handled explicitly. Reset plan is a pure descriptor, not applied. Master reset may be asserted before PHY startup. Preflight is conservative and not exhaustive; GRF mode, slave reset, VOP bus dependencies, parent clocks, ownership, pin mux, panel power still require verification.

Cold power-on not implemented: VOP requires clock dependencies, power request, possible memory reset, repair wait, exit idle, QoS handling. Do not simply force power gate. First use known-good boot context for read-only snapshot and compare against cold state. No board or build test run in this stage.
