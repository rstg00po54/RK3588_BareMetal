// SPDX-License-Identifier: GPL-2.0-only
/* Clock fields cross-checked against Rockchip U-Boot and Linux clk-rk3588.c. */
#include "display_cru.h"
#define SEL(n) (0xfd7c0300u + 4u * (n))
#define GATE(n) (0xfd7c0800u + 4u * (n))
#define B(n) (1u << (n))
#define ROOT_MASK (B(0) | B(1) | B(2) | B(3) | B(8) | B(9))
static int choose(const uint32_t a[4], uint32_t target, unsigned max, unsigned *parent,
                  unsigned *div)
{
    for (unsigned i = 0; i < 4; i++)
        if (a[i] && a[i] % target == 0 && a[i] / target >= 1 && a[i] / target <= max)
        {
            *parent = i;
            *div = a[i] / target;
            return 0;
        }
    return -1;
}
static struct rk_display_write masked(uintptr_t a, uint32_t m, uint32_t v)
{
    return (struct rk_display_write){a, (m << 16) | (v & m)};
}
int display_cru_make_plan(unsigned port, const struct display_pll_rates *r, uint32_t pixel,
                          uint32_t sys, struct display_cru_plan *out)
{
    if (!out || !r || port > 1 || !pixel || pixel % 4 || pixel > 600000000u || !sys ||
        sys % 40000000u || sys / 40000000u > 31)
        return -1;
    const uint32_t p[] = {r->gpll, r->cpll, r->v0pll, r->aupll};
    const uint32_t s[] = {r->gpll, r->cpll, r->v0pll, r->spll};
    struct display_cru_plan x = {.dclk_hz = pixel, .sys_hz = sys, .port = port};
    if (choose(p, pixel, 32, &x.pixel_parent, &x.pixel_div) ||
        choose(s, sys, 128, &x.sys_parent, &x.sys_div))
        return -1;
    x.root[0] = masked(GATE(52), ROOT_MASK, 0);
    /* Gate exclusive link clocks before mux change. Do not touch other VPs. */
    uint32_t host = B(4 + port) | B(6 + port), vp2 = B(1);
    x.link[0] = masked(GATE(53), host | vp2, host | vp2);
    x.link[1] = masked(GATE(52), B(12), B(12));
    x.link[2] = masked(SEL(112), 0x187f, (x.pixel_parent << 5) | (x.pixel_div - 1));
    x.link[3] = masked(SEL(114 + port), 0x1ff, (x.sys_parent << 7) | (x.sys_div - 1));
    x.link[4] = masked(GATE(52), B(12), 0);
    x.link[5] = masked(GATE(53), host | vp2 | B(8), 0);
    x.link[6] = masked(GATE(port ? 4 : 3), B(port ? 3 : 14), 0);
    x.link_count = 7;
    *out = x;
    return 0;
}
static int valid(const struct display_cru_io *io)
{
    return io && io->authorized && io->read && io->write;
}
static int expect(const struct display_cru_io *io, uintptr_t a, uint32_t mask, uint32_t want)
{
    uint32_t v;
    if (io->read(io->ctx, a, &v))
        return -2;
    return (v & mask) == want ? 0 : -3;
}
static int apply(const struct display_cru_io *io, struct rk_display_write w)
{
    uint32_t mask = w.value >> 16;
    if (io->write(io->ctx, w.addr, w.value))
        return -2;
    return expect(io, w.addr, mask, w.value & mask);
}
int display_cru_enable_roots(const struct display_cru_io *io)
{
    if (!valid(io))
        return -1;
    /* First version accepts existing ACLK root path (not div2 branch).
  * Caller verifies actual PLL and root mux rates independently. */
    int rc = expect(io, SEL(115), B(9), 0);
    if (rc)
        return rc;
    return apply(io, masked(GATE(52), ROOT_MASK, 0));
}
int display_cru_enable_link(const struct display_cru_io *io, unsigned port,
                            const struct display_pll_rates *r, uint32_t pixel, uint32_t sys)
{
    struct display_cru_plan p;
    int rc;
    if (!valid(io) || display_cru_make_plan(port, r, pixel, sys, &p))
        return -1;
    /* Require VOP domain, memory and both bus idle signals already good. */
    if ((rc = expect(io, 0xfd8d8150u, B(1), 0)) || (rc = expect(io, 0xfd8d8290u, B(16), B(16))) ||
        (rc = expect(io, 0xfd8d81f8u, B(25), 0)) ||
        (rc = expect(io, 0xfd8d810cu, B(13) | B(14), 0)) ||
        (rc = expect(io, 0xfd8d8118u, B(13) | B(14), 0)) ||
        (rc = expect(io, 0xfd8d8120u, B(13) | B(14), 0)) ||
        (rc = expect(io, GATE(52), ROOT_MASK, 0)) || (rc = expect(io, SEL(115), B(9), 0)) ||
        (rc = expect(io, GATE(1), B(1), 0)) || (rc = expect(io, 0xfd7f0810u, B(3), 0)) ||
        (rc = expect(io, 0xfd7f0338u, 0x1ff, 0)))
        return rc;
    for (unsigned i = 0; i < p.link_count; i++)
        if ((rc = apply(io, p.link[i])))
            return rc;
    return 0;
}
