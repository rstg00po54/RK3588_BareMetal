#include "second528_plan.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    struct lp4x_geo g[4] = {0};
    uint8_t mr[4] = {0x12, 0x12, 0x12, 0x12};
    struct second528_plan p = {0};
    const uint32_t observed[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    for (unsigned ch = 0; ch < 4; ch++)
        memcpy(g[ch].g, observed, sizeof observed);
    assert(!second528_plan(g, mr, 15, &p));
    const uint32_t ctl[] = {0x3f3f3f3f, 0x00070707, 0x00003f3f, 0x1f000000, 0,
                            0x1f1f0707, 0x07070707, 0x07070707, 0x07070707, 0x00000707};
    const uint32_t sys[] = {0x2021, 0xa00, 0x1400, 0x2800, 0, 0x20, 0x40, 0};
    assert(!memcmp(p.ctl_map, ctl, sizeof ctl));
    assert(!memcmp(p.sys_map, sys, sizeof sys));
    assert(p.map_index == 0 && p.ctl_mstr == 0x01080002 && p.mr14 == 0x5c &&
           p.capacity_candidate == (UINT64_C(1) << 32));
    unsigned n = 0;
    for (unsigned mask = 0; mask < 32; mask++)
        if (mask != 15)
        {
            assert(second528_plan(g, mr, mask, &p) == -1);
            n++;
        }
    for (unsigned ch = 0; ch < 4; ch++)
    {
        for (unsigned j = 0; j < 27; j++)
        {
            g[ch].g[j] ^= 1;
            assert(second528_plan(g, mr, 15, &p) == -2);
            g[ch].g[j] ^= 1;
            n++;
        }
        for (unsigned v = 0; v < 256; v++)
            if (v != 0x12)
            {
                mr[ch] = (uint8_t)v;
                assert(second528_plan(g, mr, 15, &p) == -2);
                n++;
            }
        mr[ch] = 0x12;
    }
    assert(!memcmp(p.ctl_map, ctl, sizeof ctl) && !memcmp(p.sys_map, sys, sizeof sys));
    puts("second528 plan: observed four-channel geometry PASS");
    printf("second528 plan: %u rejected inputs PASS; NO MMIO\n", n);
    return 0;
}
