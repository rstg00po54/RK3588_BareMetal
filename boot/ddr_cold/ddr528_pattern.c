#include "ddr528_pattern.h"
static uint32_t pattern(unsigned pass, unsigned n)
{
    uint32_t a = (uint32_t)(DDR528_PATTERN_BASE + 4U * n) ^ 0xa5c39e71U;
    return pass == 0 ? a : pass == 1 ? ~a : (n & 1 ? 0x55555555U : 0xaaaaaaaaU);
}
int ddr528_pattern(int (*load)(uintptr_t, uint32_t *), int (*store)(uintptr_t, uint32_t),
                   struct ddr528_pattern_result *r)
{
    if (!r || !load || !store)
        return -1;
    *r = (struct ddr528_pattern_result){0};
    for (unsigned n = 0; n < 2; n++)
    {
        r->phase = 1;
        r->address = DDR528_PATTERN_BASE;
        r->expected = n ? 0x5aa55aa5U : 0xa55aa55aU;
        if (!store(r->address, r->expected))
            return -2;
        if (!load(r->address, &r->actual))
            return -3;
        if (r->actual != r->expected)
            return -4;
    }
    for (unsigned pass = 0; pass < 3; pass++)
    {
        for (unsigned n = 0; n < DDR528_PATTERN_BYTES / 4; n++)
        {
            r->phase = 2 + 2 * pass;
            r->address = DDR528_PATTERN_BASE + 4U * n;
            r->expected = pattern(pass, n);
            if (!store(r->address, r->expected))
                return -2;
        }
        for (unsigned j = 0; j < DDR528_PATTERN_BYTES / 4; j++)
        {
            unsigned n = pass == 1 ? DDR528_PATTERN_BYTES / 4 - 1 - j : j;
            r->phase = 3 + 2 * pass;
            r->address = DDR528_PATTERN_BASE + 4U * n;
            r->expected = pattern(pass, n);
            if (!load(r->address, &r->actual))
                return -3;
            if (r->actual != r->expected)
                return -4;
        }
    }
    r->phase = 8;
    return 0;
}
