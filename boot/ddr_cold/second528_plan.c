#include "second528_plan.h"
int second528_plan(const struct lp4x_geo geo[4], const uint8_t mr8[4], unsigned candidate_mask,
                   struct second528_plan *out)
{
    if (!geo || !mr8 || !out || candidate_mask != 15)
        return -1;
    /* Exact geometry from the four physical probe results; no fallback. */
    static const uint32_t expected[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        if (mr8[ch] != 0x12)
            return -2;
        for (unsigned j = 0; j < 12; j++)
            if (geo[ch].g[j] != expected[j])
                return -2;
        for (unsigned j = 12; j < 0x6c / 4; j++)
            if (geo[ch].g[j])
                return -2;
    }
    struct second528_plan r = {0};
    /* 8cb4..91d0: single rank => table index 0 (11490). */
    static const uint32_t row0[] = {0x3f3f3f19, 0x00070707, 0x00003f3f, 0x1f000000, 0,
                                    0x1f070707, 0x07070707, 0x07070707, 0x07070707, 0x00000707};
    for (unsigned j = 0; j < 10; j++)
        r.ctl_map[j] = row0[j];
    /* 8d7c..91fc: max(row0,row1)=16, disable rows 18 and 17. */
    for (unsigned row = 18; row > 16; row--)
        r.ctl_map[5] |= 31U << (((row - 19U) & 3U) * 8U);
    /* 8d90..8da4: disable chip select address field for one rank. */
    r.ctl_map[0] |= 0x3f;
    /* bb34..bd84: exact equal four-channel, index 0, table 116c0,
     * original w3=2, w5=2, w9=0, mask=0x0ffffc00. */
    const uint32_t mask = 0x0ffffc00;
    r.sys_map[0] = (2U << 4) | (2U << 12) | 1;
    r.sys_map[1] = (0x800U & mask) | (16U << 5);
    r.sys_map[2] = (0x1000U & mask) | (32U << 5);
    r.sys_map[3] = (0x2000U & mask) | (64U << 5);
    r.sys_map[5] = 8U << 2;
    r.sys_map[6] = 16U << 2;
    r.ctl_mstr = 0x01080002; /* existing fixed controller mode1 profile */
    r.mr14 = 0x5c;           /* observed first-probe timing bank low byte, provisional */
    r.capacity_candidate = UINT64_C(1) << 32;
    *out = r;
    return 0;
}
