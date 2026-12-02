#ifndef RK3588_DCPHY_H
#define RK3588_DCPHY_H
#include <stdint.h>
#include <stddef.h>
struct dcphy_pll {
    uint8_t p, s;
    uint16_t m;
    int16_t k;
    uint64_t rate_hz;
};
/* Calculate a candidate, never writes hardware. Exact target within 80M..4.5G. */
int dcphy_pll_solve(uint32_t ref_hz, uint64_t target_hz, struct dcphy_pll *out);
struct dcphy_reg {
    uint16_t offset;
    uint32_t mask, value;
};
/* Configuration only, excludes PLL_EN. Returns zero if invalid or SSC needed. */
size_t dcphy_pll_plan(const struct dcphy_pll *pll, struct dcphy_reg out[7]);
/* Enable plan only; execute after PLL lock and timing configuration. */
size_t dcphy_lane_plan(unsigned lanes, struct dcphy_reg out[10]);
enum {
    DCPHY_PLL_CON0 = 0x100,
    DCPHY_PLL_STAT0 = 0x140,
    DCPHY_PLL_ENABLE = 1u << 12,
    DCPHY_PLL_LOCK = 1u
};
#endif
