# RK3588 MIPI-DSI2 bring-up (v0.1)

Target RK3588/RK3588S, single DSI port, D-PHY TX, initially SRAM payload under an existing bootloader. No change to DDR firmware or flash. Use existing known-good DDR loader later for framebuffer.

## Verified address map

| Block | Base |
|---|---|
| CRU | 0xfd7c0000 |
| VOP2 | 0xfdd90000 |
| VOP GRF | 0xfd5a4000 |
| DSI0 / DSI1 | 0xfde20000 / 0xfde30000 |
| DCPHY0 / DCPHY1 | 0xfeda0000 / 0xfedb0000 |
| DCPHY GRF0 / GRF1 | 0xfd5e8000 / 0xfd5ec000 |

## Clock dependency

DSI0/1 depend on PD_VOP, PCLK_DSIHOST0/1, CLK_DSIHOST0/1 and respective APB reset. PCLK_DSIHOST0/1 derive from pclk_vop_root. Mainline clock table identifies CLKGATE_CON(53) bits 4/5 (pclk) and 6/7 (sys), CLKSEL_CON(114/115) mux bits 8:7 and divider bits 6:0. Parent clocks and power/reset sequencing still need extraction before any writes. DCPHY uses PCLK_MIPI_DCPHYn and CLK_USBDPPHY_MIPIDCPPHY_REF, four reset lines (master, APB, GRF, slave). Do not assume these are enabled on cold boot.

## Checkpoints

1. Capture reference board DTS and panel compatible, lanes, pixel clock, timing, reset GPIO, power rails and init command sequence. Identify DSI0 or DSI1 physically.
2. Extract PMU domain dependencies, CRU parent gates and reset bits from vendor and upstream. Verify read-only snapshot against known working Linux/bootloader. MMIO can hang when domain or clocks are off; never blind-scan.
3. Enable VOP domain, host APB clocks/reset in isolated test. Confirm known DSI2 registers readable. No legacy DSI offsets.
4. Configure Samsung DC-PHY clock/PLL and lane timings, poll lock with timeout; send LP DCS commands only after board panel power/reset is confirmed.
5. Configure VOP2 route, video timing, one window and reserved DDR framebuffer; handle cache clean and display MMU/bypass explicitly. Test color bars.

## Source references

- Pinned DTS: https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/ca58a3dde621067333f481547db4afc587d7708a/arch/arm64/boot/dts/rockchip/rk3588-base.dtsi
- Clock tree: https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/79ba234b396b0fdcb3a82dd8aa872348f4069aae/drivers/clk/rockchip/clk-rk3588.c
- DSI2 host: https://codebrowser.dev/linux/linux/drivers/gpu/drm/bridge/synopsys/dw-mipi-dsi2.c.html
- Rockchip glue and PHY research entry: https://rockchip.100ask.net/docs/DshanPi-A1/%E5%8E%9F%E5%8E%82%E5%9C%A8%E7%BA%BF%E6%96%87%E6%A1%A3/Common/DISPLAY/MIPI-DSI2-%E5%BC%80%E5%8F%91%E6%8C%87%E5%8D%97/
- Next: vendor drivers/gpu/drm/rockchip/dw-mipi-dsi2-rockchip.c, rockchip_drm_vop2.c; drivers/phy/rockchip/phy-rockchip-samsung-dcphy.c; PMU domains and reset tables.

Status: source study only; hardware untested. No panel configuration selected.
