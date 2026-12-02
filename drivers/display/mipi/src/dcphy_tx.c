#include "dcphy_tx.h"
/* Register values based on RK3588 upstream PHY driver, Linux v6.19-rc8.
 * Selected discrete timing profiles; no extrapolation. */
struct timing
{
    unsigned mbps;
    uint8_t cp, cz, post, ct, hp, hz, ht, lpx, exit;
};
static const struct timing profiles[] = {
    {800, 31, 12, 2, 53, 32, 4, 46, 23, 4},
    {960, 38, 15, 3, 59, 39, 5, 52, 29, 5},
    {1000, 39, 16, 3, 60, 40, 6, 53, 29, 5},
};
static int put(const struct dcphy_io *io, uint16_t off, uint32_t val)
{
    return io->write(io->ctx, off, val) ? -2 : 0;
}
static int update(const struct dcphy_io *io, uint16_t off, uint32_t mask, uint32_t val)
{
    uint32_t old;
    if (mask == UINT32_MAX)
        return put(io, off, val);
    if (io->read(io->ctx, off, &old))
        return -2;
    return put(io, off, (old & ~mask) | (val & mask));
}
static int apply(const struct dcphy_io *io, const struct dcphy_reg *r, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (update(io, r[i].offset, r[i].mask, r[i].value))
            return -2;
    return 0;
}
static int timing_config(const struct dcphy_io *io, const struct timing *t)
{
    if (put(io, 0x300, 0xf000))
        return -2;
    for (unsigned i = 0; i < 5; i++)
    {
        uint16_t b = (uint16_t)(0x300 + 0x100 * i);
        uint32_t time1 = i ? ((uint32_t)t->hz << 8) | t->hp : ((uint32_t)t->cz << 8) | t->cp;
        uint32_t time2 = ((uint32_t)t->exit << 8) | (i ? t->ht : t->ct);
        if (put(io, b + 8, i ? 0x7100 : 0x71bb) ||
            put(io, b + 0x30, 0x1000 | ((uint32_t)t->lpx << 4)) || put(io, b + 0x34, time1) ||
            put(io, b + 0x38, time2) || put(io, b + 0x3c, i ? 0x30 : t->post) ||
            put(io, b + 0x40, 0x1f4))
            return -2;
    }
    return 0;
}
static int cleanup(const struct dcphy_io *io)
{
    int failed = io->reset(io->ctx, DCPHY_MASTER_RESET, 1) != 0;
    for (unsigned i = 0; i < 5; i++)
        if (update(io, (uint16_t)(0x300 + i * 0x100), 1, 0))
            failed = 1;
    if (update(io, DCPHY_PLL_CON0, DCPHY_PLL_ENABLE, 0))
        failed = 1;
    return failed ? -4 : 0;
}
int dcphy_tx_start(const struct dcphy_io *io, uint32_t ref, uint64_t rate, unsigned lanes)
{
    const struct timing *t = 0;
    struct dcphy_pll pll;
    struct dcphy_reg regs[10];
    int rc = -2, locked = 0;
    uint32_t status;
    if (!io || !io->read || !io->write || !io->reset || !io->delay_us || lanes < 1 || lanes > 4)
        return -1;
    for (size_t i = 0; i < sizeof(profiles) / sizeof(profiles[0]); i++)
        if (rate == (uint64_t)profiles[i].mbps * 1000000)
            t = &profiles[i];
    if (!t || dcphy_pll_solve(ref, rate, &pll) || pll.rate_hz != rate)
        return -1;
    if (!dcphy_pll_plan(&pll, regs))
        return -1;
    if (io->reset(io->ctx, DCPHY_APB_RESET, 1))
        return -2;
    io->delay_us(io->ctx, 1);
    if (io->reset(io->ctx, DCPHY_APB_RESET, 0))
        return -2;
    if (io->reset(io->ctx, DCPHY_MASTER_RESET, 1))
        return -2;
    if (update(io, DCPHY_PLL_CON0, DCPHY_PLL_ENABLE, 0) || put(io, 0x0000, 0x10) ||
        put(io, 0x0004, 0x110) || put(io, 0x0008, 0x3223) || update(io, 0x0010, 0x60, 0) ||
        apply(io, regs, 7) || timing_config(io, t) ||
        update(io, DCPHY_PLL_CON0, DCPHY_PLL_ENABLE, DCPHY_PLL_ENABLE))
        goto fail;
    for (unsigned i = 0; i <= 20; i++)
    {
        if (io->read(io->ctx, DCPHY_PLL_STAT0, &status))
            goto fail;
        if (status & DCPHY_PLL_LOCK)
        {
            locked = 1;
            break;
        }
        if (i < 20)
            io->delay_us(io->ctx, 1000);
    }
    if (!locked)
    {
        rc = -3;
        goto fail;
    }
    if (apply(io, regs, dcphy_lane_plan(lanes, regs)))
        goto fail;
    if (io->reset(io->ctx, DCPHY_MASTER_RESET, 0))
        goto fail;
    io->delay_us(io->ctx, 100);
    return 0;
fail:
    return cleanup(io) ? -4 : rc;
}
