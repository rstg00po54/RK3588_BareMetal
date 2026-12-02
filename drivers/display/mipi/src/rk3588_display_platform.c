// SPDX-License-Identifier: GPL-2.0-or-later
#include "rk3588_display_platform.h"
#define CRU 0xfd7c0000u
#define PMU 0xfd8d8000u
#define PMU_CRU (CRU + 0x30000u)
#define GATE(n) (CRU + 0x800u + 4u * (n))
#define SELECT(n) (CRU + 0x300u + 4u * (n))
#define RESET(n) (CRU + 0xa00u + 4u * (n))
#define B(n) (1u << (n))
int rk_display_reset_plan(unsigned port, enum rk_display_reset line, int asserted,
                          struct rk_display_write *out)
{
    unsigned id;
    if (port > 1 || !out)
        return -1;
    switch (line)
    {
        case RK_DSI_APB:
            id = 852 + port;
            break;
        case RK_DSI_SYS:
            id = 854 + port;
            break;
        case RK_PHY_APB:
            id = port ? 67 : 62;
            break;
        case RK_PHY_GRF:
            id = port ? 68 : 63;
            break;
        case RK_PHY_DIGITAL:
            id = port ? 64 : 59;
            break;
        case RK_PHY_MASTER:
            id = 786499 + 2 * port;
            break;
        case RK_PHY_SLAVE:
            id = 786500 + 2 * port;
            break;
        default:
            return -1;
    }
    uint32_t bit = B(id % 16);
    out->addr = RESET(id / 16);
    out->value = (bit << 16) | (asserted ? bit : 0);
    return 0;
}
int rk_display_preflight(unsigned port, const uint32_t rates[4], rk_display_read read, void *ctx,
                         struct rk_display_snapshot *out)
{
    if (port > 1 || !rates || !read || !out)
        return -1;
    struct rk_display_snapshot s = {0};
    unsigned bank = port ? 4 : 3, phybit = port ? 3 : 14;
#define GET(field, addr)                                                                           \
    do                                                                                             \
    {                                                                                              \
        if (read(ctx, (addr), &s.field))                                                           \
            return -2;                                                                             \
    } while (0)
    GET(power_gate, PMU + 0x150);
    GET(repair, PMU + 0x290);
    GET(memory, PMU + 0x1f8);
    GET(idle_req, PMU + 0x10c);
    GET(idle_ack, PMU + 0x118);
    GET(idle_status, PMU + 0x120);
    GET(host_gate, GATE(53));
    GET(root_gate, GATE(52));
    GET(top_gate, GATE(1));
    GET(phy_gate, GATE(bank));
    GET(ref_gate, PMU_CRU + 0x810);
    GET(ref_sel, PMU_CRU + 0x338);
    GET(host_sel, SELECT(114 + port));
    GET(host_reset, RESET(53));
    GET(phy_reset, RESET(bank));
    GET(master_reset, PMU_CRU + 0xa10);
#undef GET
    uint32_t idle = B(13) | B(14), hostbits = B(4 + port) | B(6 + port);
    if ((s.power_gate & B(1)) || !(s.repair & B(16)))
        s.blockers |= RK_DISP_DOMAIN;
    if (s.memory & B(25))
        s.blockers |= RK_DISP_MEMORY;
    if ((s.idle_req | s.idle_ack | s.idle_status) & idle)
        s.blockers |= RK_DISP_IDLE;
    if (s.host_gate & hostbits)
        s.blockers |= RK_DISP_HOST_CLOCK;
    if ((s.root_gate & B(3)) || (s.top_gate & B(1)))
        s.blockers |= RK_DISP_ROOT_CLOCK;
    if (s.phy_gate & B(phybit))
        s.blockers |= RK_DISP_PHY_CLOCK;
    /* Initial module requires 24MHz from xin24m, divider 1. No shared clock writes. */
    if ((s.ref_gate & B(3)) || (s.ref_sel & 0x1ffu))
        s.blockers |= RK_DISP_REF_CLOCK;
    uint32_t parent = rates[(s.host_sel >> 7) & 3], div = (s.host_sel & 127) + 1;
    s.sys_hz = parent / div;
    if (!s.sys_hz || parent % div || s.sys_hz % 40000000u || s.sys_hz / 40000000u > 31)
        s.blockers |= RK_DISP_SYS_RATE;
    if (s.host_reset & hostbits)
        s.blockers |= RK_DISP_HOST_RESET;
    if (s.phy_reset & (B(phybit) | B(phybit + 1)))
        s.blockers |= RK_DISP_PHY_APB_RESET;
    /* Digital reset lives in a different bit from master. Master may remain asserted
       until the PHY executor releases it; snapshot reports it but does not require release. */
    if (s.phy_reset & B(port ? 0 : 11))
        s.blockers |= RK_DISP_PHY_DIGITAL_RESET;
    *out = s;
    return 0;
}
