// SPDX-License-Identifier: GPL-2.0-only
#include "display_mmio.h"
#include "rk3588_display.h"
static int valid(const struct display_mmio *m)
{
    return m && m->authorized && m->port < 2 && m->read32 && m->write32 && m->delay_us;
}
static int read_at(struct display_mmio *m, uintptr_t base, uint16_t off, unsigned limit,
                   uint32_t *v)
{
    return !valid(m) || !v || (off & 3) || off >= limit ? -1 : m->read32(m->ctx, base + off, v);
}
static int write_at(struct display_mmio *m, uintptr_t base, uint16_t off, unsigned limit,
                    uint32_t v)
{
    return !valid(m) || (off & 3) || off >= limit ? -1 : m->write32(m->ctx, base + off, v);
}
static uintptr_t host_base(const struct display_mmio *m)
{
    return m && m->port == 1 ? RK3588_DSI1_BASE : RK3588_DSI0_BASE;
}
static uintptr_t phy_base(const struct display_mmio *m)
{
    return m && m->port == 1 ? RK3588_DCPHY1_BASE : RK3588_DCPHY0_BASE;
}
static int host_rd(void *p, uint16_t o, uint32_t *v)
{
    return read_at(p, host_base(p), o, 0x46c, v);
}
static int host_wr(void *p, uint16_t o, uint32_t v)
{
    return write_at(p, host_base(p), o, 0x46c, v);
}
static int phy_rd(void *p, uint16_t o, uint32_t *v)
{
    return read_at(p, phy_base(p), o, 0x800, v);
}
static int phy_wr(void *p, uint16_t o, uint32_t v)
{
    return write_at(p, phy_base(p), o, 0x800, v);
}
int display_mmio_vop_read(void *p, uint16_t o, uint32_t *v)
{
    return read_at(p, RK3588_VOP_BASE, o, 0x2000, v);
}
int display_mmio_vop_write(void *p, uint16_t o, uint32_t v)
{
    return write_at(p, RK3588_VOP_BASE, o, 0x2000, v);
}
static void delay(void *p, unsigned us)
{
    struct display_mmio *m = p;
    m->delay_us(m->ctx, us);
}
static int reset_line(struct display_mmio *m, enum rk_display_reset r, int a)
{
    struct rk_display_write w;
    if (!valid(m) || rk_display_reset_plan(m->port, r, a, &w))
        return -1;
    return m->write32(m->ctx, w.addr, w.value);
}
static int host_reset(void *p, int a)
{
    return reset_line(p, RK_DSI_APB, a);
}
static int phy_reset(void *p, enum dcphy_reset r, int a)
{
    if (r == DCPHY_APB_RESET)
        return reset_line(p, RK_PHY_APB, a);
    if (r == DCPHY_MASTER_RESET)
        return reset_line(p, RK_PHY_MASTER, a);
    return -1;
}
static int power(void *p, int on)
{
    struct display_mmio *m = p;
    if (!valid(m))
        return -1;
    struct dcphy_io io = {m, phy_rd, phy_wr, phy_reset, delay};
    if (on)
        return dcphy_tx_start(&io, m->ref_hz, m->lane_hz, m->lanes);
    int bad = phy_reset(m, DCPHY_MASTER_RESET, 1) != 0;
    for (unsigned i = 0; i < 5; i++)
    {
        uint16_t off = (uint16_t)(0x300 + i * 0x100);
        uint32_t v;
        if (phy_rd(m, off, &v) || phy_wr(m, off, v & ~1u))
            bad = 1;
    }
    uint32_t v;
    if (phy_rd(m, 0x100, &v) || phy_wr(m, 0x100, v & ~(1u << 12)))
        bad = 1;
    return bad ? -4 : 0;
}
int display_mmio_bind(struct display_mmio *m, struct dsi2_io *out)
{
    /* Binding is pure; the callbacks still require authorization per access. */
    if (!m || m->port > 1 || !m->read32 || !m->write32 || !m->delay_us || !out ||
        m->ref_hz != 24000000u ||
        (m->lane_hz != 800000000u && m->lane_hz != 960000000u && m->lane_hz != 1000000000u) ||
        m->lanes < 1 || m->lanes > 4)
        return -1;
    *out = (struct dsi2_io){m, host_rd, host_wr, delay, host_reset, power};
    return 0;
}
