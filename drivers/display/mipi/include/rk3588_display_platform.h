/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef RK3588_DISPLAY_PLATFORM_H
#define RK3588_DISPLAY_PLATFORM_H
#include <stdint.h>
#include <stddef.h>
enum rk_display_reset
{
    RK_DSI_APB,
    RK_DSI_SYS,
    RK_PHY_APB,
    RK_PHY_GRF,
    RK_PHY_MASTER,
    RK_PHY_SLAVE,
    RK_PHY_DIGITAL
};
struct rk_display_write
{
    uintptr_t addr;
    uint32_t value;
};
/* U-Boot flat reset ID mapping; only listed display resets allowed. */
int rk_display_reset_plan(unsigned port, enum rk_display_reset line, int assert_reset,
                          struct rk_display_write *out);
enum rk_display_blocker
{
    RK_DISP_DOMAIN = 1u,
    RK_DISP_MEMORY = 2u,
    RK_DISP_IDLE = 4u,
    RK_DISP_HOST_CLOCK = 8u,
    RK_DISP_PHY_CLOCK = 16u,
    RK_DISP_REF_CLOCK = 32u,
    RK_DISP_SYS_RATE = 64u,
    RK_DISP_HOST_RESET = 128u,
    RK_DISP_PHY_APB_RESET = 256u,
    RK_DISP_ROOT_CLOCK = 512u,
    RK_DISP_PHY_DIGITAL_RESET = 1024u
};
struct rk_display_snapshot
{
    uint32_t power_gate, repair, memory, idle_req, idle_ack, idle_status;
    uint32_t host_gate, root_gate, top_gate, phy_gate, ref_gate, ref_sel, host_sel;
    uint32_t host_reset, phy_reset, master_reset;
    uint32_t sys_hz, blockers;
};
typedef int (*rk_display_read)(void *, uintptr_t, uint32_t *);
/* Reads only PMU/CRU. parent_hz order: GPLL CPLL V0PLL SPLL, externally verified.
 * 0 means snapshot obtained, inspect blockers; negative means invalid/I/O failure.
 * No claim of safe display access even if blockers=0; board ownership/GRF remain. */
int rk_display_preflight(unsigned port, const uint32_t parent_hz[4], rk_display_read read,
                         void *ctx, struct rk_display_snapshot *out);
#endif
