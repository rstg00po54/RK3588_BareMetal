#ifndef DSI2_UBOOT_PLAN_H
#define DSI2_UBOOT_PLAN_H
#include <stdint.h>
/* GPL-2.0-or-later: hardware field calculations based on Rockchip U-Boot
 * dw_mipi_dsi2.c (C) 2008-2017 Fuzhou Rockchip Electronics Co., Ltd.
 * See docs/stage05_uboot.md for source blob. Pure plan, no MMIO. */
struct dsi2_uboot_config {
    unsigned lanes, vc;
    uint32_t sys_hz, pixel_hz, lane_hz;
    uint32_t lpx_ps, hs_prepare_ps, hs_zero_ps, hs_trail_ps, hs_exit_ps;
    int eotp;
};
struct dsi2_uboot_plan {
    uint32_t phy_mode, phy_clk, ipi_ratio, sys_ratio, lp2hs, hs2lp;
    uint32_t general, vcid;
};
int dsi2_uboot_manual_plan(const struct dsi2_uboot_config *c, struct dsi2_uboot_plan *p);
#endif
