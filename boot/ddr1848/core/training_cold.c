#include "training_cold.h"
#include "training_mode8.h"
#define CT 0u
#define PH 1u
#define RD(s, o) io->read(io->ctx, (s), (o))
#define WR(s, o, v) io->write(io->ctx, (s), (o), (v))
#define RM(s, o, k, v) WR(s, o, (RD(s, o) & (uint32_t)(k)) | (uint32_t)(v))
#define C(o) (0x10000u + (o))
static unsigned prepare(const struct cold_io *io)
{
    unsigned changed = !(RD(CT, C(0x280)) & 0x80000000u);
    if (changed)
        RM(CT, C(0x280), ~0u, 0x80000000u);
    RM(CT, C(0x208), ~0u, 1);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
    RM(PH, 4, ~0x400000u, 0);
    RM(PH, 0x50, ~0x10000000u, 0);
    RM(PH, 0xb0, ~0u, 0x800000u);
    RM(PH, 8, 0xf80fffffu, 0x800000u);
    return changed;
}
static void finish(const struct cold_io *io, unsigned changed)
{
    RM(PH, 0xb0, ~0x800000u, 0);
    RM(PH, 0x160, ~1u, 0);
    RM(PH, 0x50, ~0u, 0x1000000u);
    io->delay(io->ctx, 1);
    RM(PH, 0x50, ~0x1000000u, 0);
    if (changed)
        RM(CT, C(0x280), 0x7fffffffu, 0);
    RM(CT, C(0x208), ~1u, 0);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
}
static int wait(const struct cold_io *io, uint32_t off, uint32_t mask, uint32_t expect,
                unsigned polls)
{
    while (polls--)
        if ((RD(CT, C(off)) & mask) == expect)
            return 0;
    return -3;
}
static int dfi(const struct cold_io *io, uint32_t field, unsigned polls)
{
    WR(CT, C(0xc80), 0);
    RM(CT, 0x580, 0xffc0ffffu, field << 16);
    WR(CT, C(0xc80), 1);
    return wait(io, 0xc84, 1, 1, polls);
}
static int mr12(const struct cold_io *io, unsigned polls, uint32_t *value)
{
    WR(CT, C(0x80), 0x01000030);
    if (wait(io, 0x90, 1, 0, polls))
        return -3;
    WR(CT, C(0x80), 0x11);
    WR(CT, C(0x84), 0xc00);
    RM(CT, C(0x80), ~0u, 0x80000000u);
    if (wait(io, 0x80, 0x80000000u, 0, polls) || wait(io, 0x90, 0x10000, 0x10000, polls))
        return -3;
    *value = RD(CT, C(0x94)) & 255;
    return 0;
}
static int valid(const struct cold_io *io, unsigned polls)
{
    return io && io->read && io->write && io->delay && polls;
}
int cold_mr12_scan(const struct cold_io *io, unsigned polls, unsigned recheck, uint32_t *chosen)
{
    if (!valid(io, polls) || !chosen)
        return -2;
    unsigned changed = prepare(io);
    uint32_t base = RD(PH, 0) & 63u, mask = 0;
    for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2)
    {
        RM(PH, 0xa2c, 0xfffff83fu, d << 6);
        uint32_t expect = RD(CT, 0x508) & 65535u, val;
        if (dfi(io, base - 3u + d, polls) || mr12(io, polls, &val))
            return -3;
        if (val == expect)
            mask |= 1u << d;
    }
    int d = training_select(base, mask);
    if (d < 0)
        return -1;
    RM(PH, 0xa2c, 0xfffff83fu, (uint32_t)d << 6);
    RM(PH, 0x688, 0xfffffe1fu, 0x100);
    if (dfi(io, base - 3u + (uint32_t)d, polls))
        return -3;
    /* Optional stronger check: re-read MR12 at selected sample. Not vendor behavior. */
    if (recheck)
    {
        uint32_t expected = RD(CT, 0x508) & 65535u, v;
        if (mr12(io, polls, &v))
            return -3;
        if (v != expected)
            return -4;
    }
    *chosen = (uint32_t)d;
    finish(io, changed);
    return 0;
}
static uint32_t rdphy(void *x, uint32_t o)
{
    const struct cold_io *io = x;
    return RD(PH, o);
}
static void wrphy(void *x, uint32_t o, uint32_t v)
{
    const struct cold_io *io = x;
    WR(PH, o, v);
}
static void delayphy(void *x, uint32_t us)
{
    const struct cold_io *io = x;
    io->delay(io->ctx, us);
}
int cold_mode8(const struct cold_io *io, unsigned rank, unsigned polls)
{
    if (!valid(io, polls) || (rank != 0 && rank != 1 && rank != 3))
        return -2;
    unsigned changed = prepare(io);
    struct training_io p = {(void *)io, rdphy, wrphy};
    /* At <=532 MHz, 4530..453c bypass rank1, normalize selector3 to 0. */
    if (RD(PH, 0xb8) >> 30)
        return -2;
    (void)RD(PH, 4);
    if (rank == 1)
    {
        finish(io, changed);
        return 0;
    }
    int r = training_mode8_after_dispatch(&p, delayphy, 0, polls);
    if (r)
        return r == -5 ? -1 : r;
    finish(io, changed);
    return 0;
}
