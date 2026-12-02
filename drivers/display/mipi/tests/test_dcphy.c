#include <assert.h>
#include "dcphy.h"
int main(void)
{
    struct dcphy_pll p;
    struct dcphy_reg regs[10];
    assert(dcphy_pll_solve(24000000, 960000000, &p) == 0);
    assert(p.rate_hz == 960000000 && p.p == 1 && p.s == 2 && p.m == 80 && p.k == 0);
    assert(dcphy_pll_plan(&p, regs) == 7 && regs[0].value == 0x201 && regs[2].value == 80);
    assert(dcphy_pll_solve(24000000, 1000000000, &p) == 0);
    assert(p.rate_hz == 1000000000);
    assert(dcphy_pll_solve(24000000, 4500000000ull, &p) == 0);
    assert(p.rate_hz == 4500000000ull && dcphy_pll_plan(&p, regs) == 0);
    assert(dcphy_pll_solve(0, 960000000, &p) < 0);
    assert(dcphy_pll_solve(24000000, 4500000001ull, &p) < 0);
    assert(dcphy_lane_plan(4, regs) == 10 && regs[2].offset == 0x704 && regs[9].offset == 0x400);
    assert(dcphy_lane_plan(1, regs) == 4 && regs[3].offset == 0x400);
    assert(dcphy_lane_plan(0, regs) == 0);
    return 0;
}
