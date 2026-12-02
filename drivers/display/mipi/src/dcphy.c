#include "dcphy.h"

static uint64_t rounded(uint64_t n, uint64_t d)
{
    return (n + d / 2) / d;
}
int dcphy_pll_solve(uint32_t ref, uint64_t target, struct dcphy_pll *out)
{
    uint64_t best = UINT64_MAX;
    struct dcphy_pll result = {0};
    if (!out || ref < 6000000u || ref > 1000000000u || target < 80000000ull ||
        target > 4500000000ull)
        return -1;
    for (unsigned s = 0; s <= 6; ++s)
    {
        uint64_t vco = target << s;
        if (vco < 2600000000ull || vco > 6600000000ull)
            continue;
        for (unsigned p = 1; p <= 63; ++p)
        {
            if (ref < 6000000ull * p || ref > 30000000ull * p)
                continue;
            uint64_t q = rounded(vco * p * 65536ull, 2ull * ref);
            unsigned m = (unsigned)((q + 32768) / 65536);
            int64_t k = (int64_t)q - (int64_t)m * 65536;
            if (m < 64 || m > 1023 || k < -32767 || k > 32767)
                continue;
            uint64_t actual_vco = rounded(2ull * ref * q, 65536ull * p);
            if (actual_vco < 2600000000ull || actual_vco > 6600000000ull)
                continue;
            uint64_t actual = rounded(2ull * ref * q, 65536ull * p * (1u << s));
            if (actual < 80000000ull || actual > 4500000000ull)
                continue;
            uint64_t err = actual > target ? actual - target : target - actual;
            if (err < best)
            {
                result =
                    (struct dcphy_pll){(uint8_t)p, (uint8_t)s, (uint16_t)m, (int16_t)k, actual};
                best = err;
            }
        }
    }
    if (!result.p)
        return -2;
    *out = result;
    return 0;
}
size_t dcphy_pll_plan(const struct dcphy_pll *pll, struct dcphy_reg out[7])
{
    if (!pll || !out || !pll->p || pll->p > 63 || pll->s > 6 || pll->m < 64 || pll->m > 1023 ||
        pll->k == INT16_MIN || pll->rate_hz < 80000000ull || pll->rate_hz > 2500000000ull)
        return 0;
    out[0] = (struct dcphy_reg){0x100, 0x073f, ((uint32_t)pll->s << 8) | pll->p};
    out[1] = (struct dcphy_reg){0x104, UINT32_MAX, (uint16_t)pll->k};
    out[2] = (struct dcphy_reg){0x108, 0x03ff, pll->m};
    out[3] = (struct dcphy_reg){0x110, 1u << 11, 0};
    out[4] = (struct dcphy_reg){0x114, UINT32_MAX, 0x500};
    out[5] = (struct dcphy_reg){0x11c, UINT32_MAX, 0xf000};
    out[6] = (struct dcphy_reg){0x120, UINT32_MAX, 0xf000};
    return 7;
}
size_t dcphy_lane_plan(unsigned lanes, struct dcphy_reg out[10])
{
    if (!out || lanes < 1 || lanes > 4)
        return 0;
    size_t n = 0;
    out[n++] = (struct dcphy_reg){0x304, UINT32_MAX, 0x2000};
    out[n++] = (struct dcphy_reg){0x300, 1, 1};
    for (unsigned i = lanes; i > 0; --i)
    {
        uint16_t base = (uint16_t)(0x300 + 0x100 * i);
        out[n++] = (struct dcphy_reg){(uint16_t)(base + 4), UINT32_MAX, 0x2000};
        out[n++] = (struct dcphy_reg){base, 1, 1};
    }
    return n;
}
