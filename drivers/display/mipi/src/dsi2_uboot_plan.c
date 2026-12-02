// SPDX-License-Identifier: GPL-2.0-or-later
/* Hardware formulas based on Rockchip U-Boot dw_mipi_dsi2.c,
 * (C) Copyright 2008-2017 Fuzhou Rockchip Electronics Co., Ltd.
 * Reference blob in docs/stage05_uboot.md. */
#include "dsi2_uboot_plan.h"
static uint64_t round_div(uint64_t n, uint64_t d) {
    return (n + d / 2) / d;
}
int dsi2_uboot_manual_plan(const struct dsi2_uboot_config *c, struct dsi2_uboot_plan *p) {
    if (!c || !p || c->lanes < 1 || c->lanes > 4 || c->vc > 3 || !c->sys_hz || !c->pixel_hz ||
        c->pixel_hz % 4 || c->lane_hz < 80000000u || c->lane_hz > 2500000000u || !c->lpx_ps ||
        !c->hs_prepare_ps || !c->hs_zero_ps || !c->hs_trail_ps || !c->hs_exit_ps)
        return -1;
    /* Initial PHY module uses 20MHz escape-clock timing counters. */
    if (c->sys_hz % 40000000u)
        return -1;
    uint32_t div = c->sys_hz / 40000000u;
    if (!div || div > 31)
        return -1;
    uint64_t hs = round_div(c->lane_hz, 16);
    uint64_t ipi = round_div(hs << 16, c->pixel_hz / 4);
    uint64_t sys = round_div(hs << 16, c->sys_hz);
    /* Round up period in ps. Deliberately avoid ALIGN() with a
     * non-power-of-two clock rate. */
    uint64_t period = (1000000000000ull + hs - 1) / hs;
    uint64_t lp = round_div(((uint64_t)c->lpx_ps + c->hs_prepare_ps + c->hs_zero_ps) << 16, period);
    uint64_t hp = round_div(((uint64_t)c->hs_trail_ps + c->hs_exit_ps) << 16, period);
    if (!ipi || !sys || ipi > 0x3fffff || sys > 0x1ffff || lp > 0x1fffffff || hp > 0x1fffffff)
        return -1;
    *p = (struct dsi2_uboot_plan){.phy_mode = (1u << 8) | ((c->lanes - 1) << 4),
                                  .phy_clk = (div << 8) | 1,
                                  .ipi_ratio = (uint32_t)ipi,
                                  .sys_ratio = (uint32_t)sys,
                                  .lp2hs = (uint32_t)lp,
                                  .hs2lp = (uint32_t)hp,
                                  .general = 2u | (c->eotp ? 1u : 0u),
                                  .vcid = c->vc};
    return 0;
}
