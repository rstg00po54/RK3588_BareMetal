# Stage 02: DSI2 clock and command packet research

Source checks:
- https://codebrowser.dev/linux/linux/drivers/clk/rockchip/clk-rk3588.c.html (DSIHOST gates/mux/div)
- https://codebrowser.dev/linux/linux/drivers/clk/rockchip/rst-rk3588.c.html (SOFTRST_CON53)
- https://codebrowser.dev/linux/linux/drivers/clk/rockchip/clk.h.html (CRU offsets)
- https://codebrowser.dev/linux/linux/drivers/gpu/drm/bridge/synopsys/dw-mipi-dsi2.c.html (CRI register interface)
- https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/ca58a3dde621067333f481547db4afc587d7708a/arch/arm64/boot/dts/rockchip/rk3588-base.dtsi (PD_VOP and APB reset)
 
Gate and reset register writes use upper-half write masks. Clock gate 0 enables. Reset 1 asserts. APB reset only is explicitly represented; system reset bits are documented but not exercised. Parent selection 0/1/2/3 corresponds to GPLL/CPLL/V0PLL/SPLL; choose only after measuring parent rate and target DSI system frequency. Divider field = divider - 1. Clock plan is not a power-on procedure.

Command path: DCS short data types 0x05 and 0x15, long 0x39. Long payload words written before CRI_TX_HDR; LP flag is header bit 24. Actual MMIO transmit and response handling not yet implemented. Do not send packets before PHY/host mode setup and panel power sequence. 
Host-only test command:
    cc -std=c11 -Wall -Wextra -Werror -Iinclude src/dsi2_core.c tests/test_dsi2.c -o /tmp/test_dsi2 && /tmp/test_dsi2
No hardware test performed.
