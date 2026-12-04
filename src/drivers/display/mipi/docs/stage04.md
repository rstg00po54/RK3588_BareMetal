# Stage 04 - bounded DPHY TX executor

Reference: Linux v6.19-rc8-185-g2687c848e578, drivers/phy/rockchip/phy-rockchip-samsung-dcphy.c (https://codebrowser.dev/linux/linux/drivers/phy/rockchip/phy-rockchip-samsung-dcphy.c.html). Register fields and three discrete hardware timing profiles derived from the documented upstream implementation. No interpolation. 34-ohm clock and 43-ohm data drive strength are RK3588-specific; do not apply to RK3576. Low-speed timing counter uses the divide-by-2 selection. The 20MHz escape clock must be provided by the caller's host setup.

The callback executor requires exclusive, cold PHY ownership, DPHY mode selected in GRF, power/clock availability, and working reset/time/MMIO callbacks. It handles APB reset pulse, master reset, bias, PLL, timing, bounded lock polling, lane enable, and calibration delay. On failure after reset setup it attempts to hold master reset and disable lanes and PLL; reports cleanup failure separately. MMIO fault or bus hang is not intrinsically caught by polling. Never run with a live display or unverified power domain. No panel power sequencing.

Supported exact 800/960/1000 Mbps rates only. High-speed deskew/SSC, other profiles, physical platform callbacks and DSI host integration remain pending. Host fake-MMIO test supplied, not yet executed. No board test.
