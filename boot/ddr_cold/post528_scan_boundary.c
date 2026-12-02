#include "post528_scan_boundary.h"
int lp4x_posttrain_grf(uint32_t, uint32_t, uint32_t *);
static int valid(const struct cold_io *i, unsigned ch)
{
    return i && i->read && i->write && i->delay_us && ch < 4;
}
static uint32_t rd(const struct cold_io *i, uintptr_t a)
{
    return i->read(i->ctx, a);
}
static void wr(const struct cold_io *i, uintptr_t a, uint32_t v)
{
    i->write(i->ctx, a, v);
}
static void rmw(const struct cold_io *i, uintptr_t a, uint32_t keep, uint32_t set)
{
    wr(i, a, (rd(i, a) & keep) | set);
}
static uintptr_t b(unsigned ch)
{
    return 0xf7000000UL + ch * 0x1000000UL;
}
static uintptr_t p(unsigned ch)
{
    return 0xfe0c0000UL + ch * 0x10000UL;
}
static uintptr_t g(unsigned ch)
{
    return ch < 2 ? 0xfd59c000UL : 0xfd59d000UL;
}
/* ccb4..cd74: save before masking; timeout requires cold reset. */
int post528_scan_pause(const struct cold_io *i, unsigned ch, unsigned polls,
                       struct post528_scan_saved *s)
{
    if (!valid(i, ch) || !polls || !s || s->active)
        return COLD_BAD_ARG;
    uintptr_t c = b(ch) + 0x10000, gc = g(ch) + 0x30 * (ch & 1), gs = g(ch) + 0x130 + 4 * (ch & 1);
    s->ch = ch;
    s->c180 = rd(i, c + 0x180);
    s->active = 1;
    rmw(i, c + 0x180, 0xfffbfd00U, 0);
    while ((rd(i, c + 0x14) & 7) != 1)
    {
        if (!--polls)
            return COLD_TIMEOUT;
        i->delay_us(i->ctx, 1);
    }
    s->g18 = rd(i, gc + 0x18) & 0xffffU;
    s->g4 = rd(i, gc + 4) & 0x1fU;
    wr(i, gc + 4, 0x001f0000);
    s->g24 = rd(i, gc + 0x24) & 0x2fffU;
    wr(i, gc + 0x24, 0x2fff0fff);
    s->g130 = rd(i, gs) & 0x4000U;
    wr(i, gs, 0x40000000);
    s->active = 2;
    return COLD_OK;
}
/* cd78..ce20: recompute latency, restore saved fields in original order. */
int post528_scan_resume(const struct cold_io *i, unsigned ch, struct post528_scan_saved *s)
{
    if (!valid(i, ch) || !s || s->active != 2 || s->ch != ch)
        return COLD_BAD_ARG;
    uintptr_t c = b(ch) + 0x10000, gc = g(ch) + 0x30 * (ch & 1), gs = g(ch) + 0x130 + 4 * (ch & 1);
    uint32_t v;
    if ((rd(i, c + 8) & 3) || lp4x_posttrain_grf(rd(i, b(ch) + 8), rd(i, b(ch) + 0x580), &v))
        return COLD_BAD_ARG;
    s->g18 = v;
    wr(i, gc + 0x18, 0xffff0000U | v);
    wr(i, gc + 4, 0x001f0000U | s->g4);
    wr(i, gc + 0x24, 0x2fff0000U | s->g24);
    wr(i, gs, 0x40000000U | s->g130);
    wr(i, c + 0x180, s->c180);
    s->active = 0;
    return COLD_OK;
}
/* 41b8 mask10, final control argument 0, observed fixed 528 path.
 * Only public entry/exit; no CA measurement or result selection here. */
int post528_scan_shell(const struct cold_io *i, unsigned ch)
{
    if (!valid(i, ch))
        return COLD_BAD_ARG;
    uintptr_t c = b(ch) + 0x10000, h = p(ch);
    unsigned restore = !(rd(i, c + 0x280) & 0x80000000U);
    if (restore)
        rmw(i, c + 0x280, ~0U, 0x80000000U);
    rmw(i, c + 0x208, ~0U, 1);
    wr(i, c + 0x208, rd(i, c + 0x208) ^ 16U);
    rmw(i, h + 4, 0xffbfffffU, 0);
    rmw(i, h + 0x50, 0xefffffffU, 0);
    rmw(i, h + 0xb0, ~0U, 0x800000);
    rmw(i, h + 8, 0xf80fffffU, 0x800000);
    rmw(i, h + 0xb0, 0xff7fffffU, 0);
    rmw(i, h + 0x160, 0xfffffffeU, 0);
    rmw(i, h + 0x50, ~0U, 0x01000000);
    i->delay_us(i->ctx, 1);
    rmw(i, h + 0x50, 0xfeffffffU, 0);
    if (restore)
        rmw(i, c + 0x280, 0x7fffffffU, 0);
    rmw(i, c + 0x208, 0xfffffffeU, 0);
    wr(i, c + 0x208, rd(i, c + 0x208) ^ 16U);
    return COLD_OK;
}
