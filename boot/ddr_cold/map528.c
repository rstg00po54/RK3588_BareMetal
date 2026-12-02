/* Fixed 528 MHz experiment. v1.18 bb34 equal-channel index 0 trace,
 * corroborated by official board UART stride/hash. No full training claim. */
#include "map528.h"
#include "second528_plan.h"
#include "post528_operating_mode.h"
#define PRIMARY ((uintptr_t)0xfd586300UL)
#define MIRROR ((uintptr_t)0xfd587240UL)
static void wr(const struct cold_io *i, uintptr_t a, uint32_t v)
{
    i->write(i->ctx, a, v);
}
static int verify(const struct cold_io *i, struct map528_result *r, unsigned step, uintptr_t a,
                  uint32_t want, uint32_t mask)
{
    r->step = step;
    r->addr = a;
    r->expected = want & mask;
    r->actual = i->read(i->ctx, a);
    return (r->actual & mask) == r->expected ? 0 : -8;
}
int map528_publish(const struct cold_io *i, const struct probe528_result *p,
                   const struct first528_result *s, unsigned post_mask, struct map528_result *r)
{
    if (!r)
        return COLD_BAD_ARG;
    *r = (struct map528_result){0};
    if (!i || !i->read || !i->write || !p || !s || p->rc || p->stage != P528_DONE || p->ch != 4 ||
        p->first.rc || p->first.stage != F528_DONE || p->first.ch != 4 || s->rc ||
        s->stage != F528_DONE || s->ch != 4 || post_mask != 15)
        return COLD_BAD_ARG;
    struct lp4x_geo geo[4];
    uint8_t mr8[4];
    struct second528_plan plan;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        geo[ch] = p->channel[ch].geometry;
        mr8[ch] = p->channel[ch].mr.mr8_rank0;
    }
    if (second528_plan(geo, mr8, p->candidate_mask, &plan))
        return COLD_BAD_ARG;
    /* Recheck live controller status after the post-second diagnostic. */
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL;
        if (verify(i, r, 1, b + 0x10000, 0x01080002, ~0U) ||
            (verify(i, r, 1, b + 0x10014, 1, 7) && !post528_operating_mode(i, b, r->actual)) ||
            verify(i, r, 1, b + 0x30004, 0x3f, ~0U) ||
            verify(i, r, 1, b + 0x3001c, 0x1f1f0707, ~0U) || verify(i, r, 1, b + 0x10514, 1, 1))
            return -8;
    }
    const uint32_t *v = plan.sys_map;
    r->step = 2;
    wr(i, PRIMARY, v[0]);
    wr(i, MIRROR, v[0]);
    wr(i, PRIMARY + 20, v[5]);
    wr(i, PRIMARY + 24, v[6]);
    for (unsigned j = 1; j <= 4; j++)
        wr(i, PRIMARY + 4 * j, v[j]);
    wr(i, PRIMARY + 28, v[7]);
    /* Original reads primary back when mirroring; reject mismatch rather
     * than publish a silently different map. No DRAM on any failure. */
    for (unsigned j = 1; j < 8; j++)
    {
        if (verify(i, r, 3, PRIMARY + 4 * j, v[j], ~0U))
            return -8;
        wr(i, MIRROR + 4 * j, r->actual);
    }
    r->step = 4;
    wr(i, 0xfd59e010UL, 0x01f00000);
    wr(i, 0xfd59800cUL, 0x001f0000);
    for (unsigned j = 0; j < 8; j++)
    {
        if (verify(i, r, 5, PRIMARY + 4 * j, v[j], ~0U) ||
            verify(i, r, 5, MIRROR + 4 * j, v[j], ~0U))
            return -8;
    }
    if (verify(i, r, 6, 0xfd59e010UL, 0, 0x1f0) || verify(i, r, 6, 0xfd59800cUL, 0, 0x1f))
        return -8;
    r->step = 7;
    return 0;
}
static uint32_t pat(unsigned k, unsigned j)
{
    uint32_t a = (uint32_t)(DDR528_SCRATCH_BASE + 4U * j) ^ 0xA5C39E71U;
    return k == 0 ? a : k == 1 ? ~a : ((j & 1) ? 0x55555555U : 0xaaaaaaaaU);
}
int map528_smoke(const struct cold_io *i, struct map528_result *r)
{
    if (!r)
        return COLD_BAD_ARG;
    *r = (struct map528_result){0};
    if (!i || !i->read || !i->write)
        return COLD_BAD_ARG;
    /* First word and complementary value; stop before bulk writes on error. */
    for (unsigned k = 0; k < 2; k++)
    {
        uint32_t v = k ? 0x5aa55aa5U : 0xa55aa55aU;
        wr(i, DDR528_SCRATCH_BASE, v);
        if (verify(i, r, 1, DDR528_SCRATCH_BASE, v, ~0U))
            return -8;
    }
    /* Write entire block before verifying to reveal address aliases. */
    for (unsigned k = 0; k < 3; k++)
    {
        for (unsigned j = 0; j < DDR528_SCRATCH_SIZE / 4; j++)
            wr(i, DDR528_SCRATCH_BASE + 4U * j, pat(k, j));
        for (unsigned n = 0; n < DDR528_SCRATCH_SIZE / 4; n++)
        {
            unsigned j = k == 1 ? DDR528_SCRATCH_SIZE / 4 - 1 - n : n;
            if (verify(i, r, 2 + k, DDR528_SCRATCH_BASE + 4U * j, pat(k, j), ~0U))
                return -8;
        }
    }
    r->step = 5;
    return 0;
}
