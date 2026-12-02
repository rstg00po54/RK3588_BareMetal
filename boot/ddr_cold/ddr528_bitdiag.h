#ifndef DDR528_BITDIAG_H
#define DDR528_BITDIAG_H
#include "ddr528_pattern.h"
/* SRAM-only, bounded 4KiB scratch. A synchronous abort stops immediately;
 * mismatches are accumulated. No PHY, mapping or permission writes here. */
struct ddr528_bitstats
{
    unsigned phase, reads, errors;
    uint32_t low, high;
    unsigned bit[32], word[16];
    struct ddr528_pattern_result first;
};
static uint32_t bitdiag_value(unsigned pass, unsigned n)
{
    uint32_t a = (uint32_t)(DDR528_PATTERN_BASE + 4U * n) ^ 0xa5c39e71U;
    switch (pass)
    {
        case 0:
            return a;
        case 1:
            return ~a;
        case 2:
            return n & 1 ? 0x55555555U : 0xaaaaaaaaU;
        case 3:
            return n & 1 ? 0xaaaaaaaaU : 0x55555555U;
        case 4:
            return 0;
        default:
            return 0xffffffffU;
    }
}
static unsigned bitdiag_sample(unsigned j)
{
    return j == 4 ? 4 : 65U * j;
}
static void bitdiag_count(struct ddr528_bitstats *s, const struct ddr528_pattern_result *p,
                          struct ddr528_pattern_result *first)
{
    uint32_t x = p->expected ^ p->actual;
    s->reads++;
    if (!x)
        return;
    if (!s->errors)
        s->first = *p;
    if (!first->phase)
        *first = *p;
    s->errors++;
    s->low |= p->expected & ~p->actual;
    s->high |= ~p->expected & p->actual;
    s->word[((p->address - DDR528_PATTERN_BASE) >> 2) & 15U]++;
    for (unsigned i = 0; i < 32; i++)
        if (x & (UINT32_C(1) << i))
            s->bit[i]++;
}
static int ddr528_bitdiag(int (*load)(uintptr_t, uint32_t *), int (*store)(uintptr_t, uint32_t),
                          void (*report)(const struct ddr528_bitstats *),
                          struct ddr528_pattern_result *r)
{
    if (!load || !store || !report || !r)
        return -1;
    *r = (struct ddr528_pattern_result){0};
    for (unsigned pass = 0; pass < 10; pass++)
    {
        struct ddr528_bitstats s = {0};
        struct ddr528_pattern_result p = {0};
        unsigned block = pass >= 1 && pass <= 6;
        unsigned count = pass == 0 ? 2 : block ? DDR528_PATTERN_BYTES / 4 : pass == 7 ? 16 : 512;
        s.phase = pass == 0 ? 1 : block ? 1 + 2 * pass : pass == 7 ? 15 : pass == 8 ? 17 : 19;
        int rc = 0;
        if (block)
        {
            p.phase = s.phase - 1;
            for (unsigned n = 0; n < count; n++)
            {
                p.address = DDR528_PATTERN_BASE + 4U * n;
                p.expected = bitdiag_value(pass - 1, n);
                if (!store(p.address, p.expected))
                {
                    rc = -2;
                    break;
                }
            }
        }
        if (!rc)
        {
            p.phase = s.phase;
            for (unsigned j = 0; j < count; j++)
            {
                unsigned n = block       ? (pass == 2 ? count - 1 - j : j)
                             : pass == 0 ? 0
                             : pass == 7 ? bitdiag_sample(j)
                                         : bitdiag_sample(j / 32);
                p.address = DDR528_PATTERN_BASE + 4U * n;
                p.actual = 0;
                if (block)
                    p.expected = bitdiag_value(pass - 1, n);
                else
                {
                    uint32_t w = UINT32_C(1) << (j & 31U);
                    p.expected = pass == 0   ? (j ? 0x5aa55aa5U : 0xa55aa55aU)
                                 : pass == 7 ? bitdiag_value(0, n)
                                 : pass == 8 ? w
                                             : ~w;
                    if (!store(p.address, p.expected))
                    {
                        rc = -2;
                        break;
                    }
                }
                if (!load(p.address, &p.actual))
                {
                    rc = -3;
                    break;
                }
                bitdiag_count(&s, &p, r);
            }
        }
        report(&s);
        if (rc)
        {
            *r = p;
            return rc;
        }
    }
    if (r->phase)
        return -4;
    r->phase = 20;
    return 0;
}
#endif
