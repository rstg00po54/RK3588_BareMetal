/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef DISPLAY_CRU_H
#define DISPLAY_CRU_H
#include "rk3588_display_platform.h"
struct display_pll_rates
{
    uint32_t gpll, cpll, v0pll, aupll, spll;
};
struct display_cru_plan
{
    struct rk_display_write root[1], link[7];
    unsigned link_count;
    uint32_t dclk_hz, sys_hz;
    unsigned pixel_parent, pixel_div, sys_parent, sys_div, port;
};
struct display_cru_io
{
    void *ctx;
    int (*read)(void *, uintptr_t, uint32_t *);
    int (*write)(void *, uintptr_t, uint32_t);
    /* Exclusive display ownership, verified stable parent clocks and
  * no concurrent firmware/clock operations required. */
    int authorized;
};
/* Zero rate means parent unavailable. Exact division only. */
int display_cru_make_plan(unsigned port, const struct display_pll_rates *, uint32_t pixel_hz,
                          uint32_t sys_hz, struct display_cru_plan *);
/* Root stage before PMU power-on; link stage after PMU success.
 * On error preserve clocks, report failure; no forced rollback.
 * Returns -1 invalid/unauthorized, -2 I/O, -3 readback/precondition. */
int display_cru_enable_roots(const struct display_cru_io *);
int display_cru_enable_link(const struct display_cru_io *, unsigned port,
                            const struct display_pll_rates *, uint32_t pixel_hz, uint32_t sys_hz);
#endif
