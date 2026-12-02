#ifndef DDR528_REPEATDIAG_H
#define DDR528_REPEATDIAG_H
#include "ddr528_pattern.h"
/* Single-write/read stability and block-write/read stability; SRAM only. */
struct repeat528_result
{
    unsigned mode, pattern, reads, bad, groups, stable_bad, variable, abort;
    uintptr_t address;
    uint32_t expected, first_bad, low, high, variation;
};
static uint32_t repeat528_value(unsigned pat, uintptr_t addr)
{
    uint32_t v = (uint32_t)addr ^ 0xa5c39e71U;
    return pat == 0   ? v
           : pat == 1 ? ~v
           : pat == 2 ? 0xffffffffU
           : pat == 3 ? 0
           : pat == 4 ? 0x55555555U
                      : 0xaaaaaaaaU;
}
static int repeat528_group(int (*load)(uintptr_t, uint32_t *), struct repeat528_result *r)
{
    uint32_t first = 0, changed = 0;
    unsigned bad = 0;
    for (unsigned k = 0; k < 8; k++)
    {
        uint32_t v = 0;
        if (!load(r->address, &v))
        {
            r->abort = 3;
            return -3;
        }
        if (!k)
            first = v;
        else
            changed |= first ^ v;
        r->reads++;
        if (v != r->expected)
        {
            if (!r->bad)
                r->first_bad = v;
            r->bad++;
            bad++;
            r->low |= r->expected & ~v;
            r->high |= ~r->expected & v;
        }
    }
    r->groups++;
    r->variation |= changed;
    if (changed)
        r->variable++;
    else if (bad)
        r->stable_bad++;
    return 0;
}
static int ddr528_repeatdiag(int (*load)(uintptr_t, uint32_t *), int (*store)(uintptr_t, uint32_t),
                             void (*report)(const struct repeat528_result *))
{
    static const unsigned offsets[] = {0,     0x10,  0x14,  0x20,  0x30,  0x40,
                                       0x110, 0x400, 0x6a0, 0x6a4, 0x6e0, 0xcc0};
    if (!load || !store || !report)
        return -1;
    unsigned bad = 0;
    for (unsigned mode = 0; mode < 2; mode++)
        for (unsigned pat = 0; pat < 6; pat++)
        {
            struct repeat528_result r = {0};
            r.mode = mode;
            r.pattern = pat;
            if (mode)
            {
                for (unsigned n = 0; n < DDR528_PATTERN_BYTES / 4; n++)
                {
                    r.address = DDR528_PATTERN_BASE + 4U * n;
                    r.expected = repeat528_value(pat, r.address);
                    if (!store(r.address, r.expected))
                    {
                        r.abort = 2;
                        report(&r);
                        return -2;
                    }
                }
            }
            for (unsigned j = 0; j < sizeof(offsets) / sizeof(offsets[0]); j++)
            {
                r = (struct repeat528_result){0};
                r.mode = mode;
                r.pattern = pat;
                r.address = DDR528_PATTERN_BASE + offsets[j];
                r.expected = repeat528_value(pat, r.address);
                for (unsigned t = 0; t < (mode ? 1U : 8U); t++)
                {
                    if (!mode && !store(r.address, r.expected))
                    {
                        r.abort = 2;
                        report(&r);
                        return -2;
                    }
                    int rc = repeat528_group(load, &r);
                    if (rc)
                    {
                        report(&r);
                        return rc;
                    }
                }
                report(&r);
                bad += r.bad;
            }
        }
    return bad ? -4 : 0;
}
#endif
