# Stage 05: Rockchip U-Boot as the primary implementation reference

Source: rockchip-linux/u-boot, next-dev, retrieved through GitHub contents API. Record exact file blob IDs for reproducibility (not commit IDs).

| File under drivers/video/drm/ | Blob SHA | Lines (including trailing split line) | License |
|---|---|---:|---|
| dw_mipi_dsi2.c | 233725b5c7ecffdec517880f8883a464c2345843 | 1458 | GPL-2.0+ |
| samsung_mipi_dcphy.c | c763d82f3a794ca11c0a9b8b6ae3e448a1600ec2 | 1950 | GPL-2.0+ |
| rockchip_vop2.c | b9aee1eaec6595417d79b2dcc234fb80f3d8e34a | 8929 | GPL-2.0-only |
| rockchip_panel.c | 700b4f9254889474a785374c8a3bfb6b74d6cf84 | 554 | GPL-2.0+ |

## Verified command path

dw_mipi_dsi2_host_softrst (line 922): APB reset 20 us, release, internal soft reset 0 then wait 100 us, release all three reset bits (7).
dw_mipi_dsi2_pre_enable (1078): reset, PWR_UP=0, select manual/automatic, configure PHY, TX options, disable IRQs, power on external PHY, PWR_UP=1, request command mode and poll MODE_STATUS (20 ms).
Manual DPHY uses PPI width 16, PHY type 0, lanes-1 in bits 5:4. Escape divider ceil(sysclk_MHz/40); PHY timing table assumes 20MHz. For initial experiment require exact 20MHz escape clock rather than assume it.
Manual ratio and timing fields (976-1021): HSTX clock=lane rate/16, IPI clock=full pixel clock/4 for single uncompressed link. Ratios Q16.16, LP2HS and HS2LP based on supplied DPHY timing in ps. Auto calculation is optional DT property, not default.
CRI transfer (445ff): update noncontinuous clock mode and LPDT_DISPLAY_CMD_EN; poll busy/FIFO bits 16/17 clear; payload before header; poll again. Read requires bit18 and response header parsing. CMD timeout 1000us, mode timeout 20000us. Read timeout based on refresh. Need inspect mipi_dsi_create_packet helper for header ECC behavior; do not infer from packet format.
GRF fields (1323ff): DSI0 offset 0, DSI1 offset 4; request HS clock bit11, gating bit10, IPI shutdown bit9, color mode bit8, color depth bits7:4, format bits3:0. GRF base and SoC routing must be separately verified from U-Boot DTS.

## PHY audit

Original timing rows (794/798/814) match our 1000/960/800 Mbps rows. RK3588 drive coding 34 ohms=0xb and 43 ohms=0; existing 0x71bb and 0x7100 match. Bias, PLL, lane timing, PLL enable, lanes enable, master reset release, 100us calibration order matches (1574ff). Original DPHY bias path does not clear BIAS_CON4 as our executor does: review before hardware. Original PHY probe only acquires master reset, not APB reset; retain APB reset as platform-specific pending verification, not a verbatim original requirement. SSC and PLL solver need further audit. No claim of full source equivalence or hardware validation.

## Scope

Single DSI, DPHY, RGB888, one VOP2 plane, no DSC initially. Extract only RK3588-specific path. Use U-Boot hardware order, replace DM/clock/reset/regmap/device tree framework with explicit verified board configuration. Preserve original copyright and applicable GPL terms in any derived code. Our new plan module is pure calculation; no MMIO and no board readiness claim.

Next: U-Boot clock/power-domain and DTS audit, DSI2 command-mode executor, real DCS transfer, panel sequence parser, VOP2 single-plane path. Do not run PHY hardware until clock/power/reset verified.
