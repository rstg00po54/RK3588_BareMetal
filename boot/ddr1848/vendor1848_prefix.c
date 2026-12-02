#include "vendor1848_prefix.h"
#if defined(VENDOR1848_PREFIX)
#define RD(a) s->base->read(s->base->ctx, (a))
#define WR(a, v) s->base->write(s->base->ctx, (a), (v))
#define TRY(expr)                                                                                  \
    do                                                                                             \
    {                                                                                              \
        int rc = (expr);                                                                           \
        if (rc)                                                                                    \
            return res->rc = rc;                                                                   \
    } while (0)
/* Original v1.18 H at 9e24: narrow fixed-board descriptor fields. */
int vendor1848_prefix(dfs_native *s, uint64_t w, unsigned size, vendor1848_result *res)
{
    if (!res)
        return -1;
    *res = (vendor1848_result){.ch = 4};
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->polls || s->ref_hz != 24000000u || !w || (w & 15) || size < SRAM_WORK_SIZE ||
        w > UINT64_MAX - SRAM_WORK_SIZE)
        return res->rc = -1;
    res->stage = 1;
    TRY(sram_workspace_prepare(s, w, size));
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF, p = w + SRAM_P_OFF, t = w + SRAM_T_OFF;
    if (RD(w + 0x48) != 0x5100 || RD(w + 0x88) != 0x210738)
        return res->rc = -2;
    WR(h + 0xec, 13);
    WR(h + 0xf0, 1);
    WR(h + 0xf4, 1);
    /* Original 9a2c..9a54 skips CED0 when STAT&7=0. Reject warm state. */
    if (RD(0xf7010014ull) & 7u)
        return res->rc = -3;
    res->stage = 2;
    WR(0xfd586300ull, 0);
    WR(0xfd587240ull, 0);
    res->stage = 3;
    TRY(main_first_native(s, h, r, p, t, 8, &res->cold.first));
    if (res->cold.first.stage != 4 || RD(r + 0x1b0) != 528 || RD(r + 0x1b4) != 8)
        return res->rc = -4;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        res->ch = ch;
        static const uint32_t want[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
        for (unsigned j = 0; j < 12; j++)
            if (RD(r + 108 * ch + 4 * j) != want[j])
                return res->rc = -5;
    }
    res->ch = 4;
    res->stage = 4;
    TRY(main_second_cold_native(s, h, r, p, t, 0, 0, &res->cold.second));
    if (res->cold.second.stage != 6 || RD(r + 0x1b0) != 1848 || RD(r + 0x1b4) != 8)
        return res->rc = -6;
    res->stage = 5;
    return 0;
}
#endif
