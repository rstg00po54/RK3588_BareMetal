#include "post528_50bc.h"
#include "post528_scheduler.h"
#include "post528_recovered.h"
int cold_mrr_fragment(const struct cold_io *, unsigned, unsigned, unsigned, unsigned, uint8_t *);
static uint32_t rd(const struct cold_io *i, uintptr_t a)
{
    return i->read(i->ctx, a);
}
static void wr(const struct cold_io *i, uintptr_t a, uint32_t v)
{
    i->write(i->ctx, a, v);
}
int post528_50bc_reference(const struct cold_io *i, const struct lp4x_geo geo[4], unsigned polls)
{
    if (!i || !i->read || !i->write || !i->delay_us || !geo || !polls)
        return COLD_BAD_ARG;
    static const uint32_t g[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        for (unsigned j = 0; j < 0x6c / 4; j++)
            if (geo[ch].g[j] != (j < 12 ? g[j] : 0))
                return COLD_BAD_ARG;
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL;
        if (rd(i, b + 0x10000) != 0x01080002U || (rd(i, b + 0x10008) & 3U))
            return COLD_BAD_ARG;
    }
    uint32_t mr8 = 0;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uint8_t v;
        int rc = cold_mrr_fragment(i, ch, 1, 8, polls, &v);
        if (rc)
            return rc;
        if (v != 0x12)
            return COLD_BAD_ARG;
        mr8 |= (uint32_t)v << (8 * ch);
    }
    wr(i, 0xfd588088UL, 0x4000f000);
    wr(i, 0xfd58808cUL, mr8);
    /* Fixed 1GiB per channel: original 1174/dec outputs at 51bc/53b8/5274.
     * Values valid only for the explicit geometry and channel order above. */
    static const struct post528_sch_input t = {10, 10, 10, 8,  33, 6,  8, 8, 22,
                                               2,  0,  1,  10, 6,  16, 0, 5};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, s = 0xfe000000UL + ch * 0x2000UL;
        uintptr_t m = 0xfd58a208UL + 8 * (ch / 2);
        wr(i, s + 8, 0);
        wr(i, m, (ch & 1) ? 0x32c512c5U : 0x100012c5U);
        wr(i, m + 4, (ch & 1) ? 0x30001005U : 0x30001001U);
        if (ch < 2)
        {
            wr(i, m + 8, 0);
            wr(i, m + 12, 0);
        }
        wr(i, s + 0xc, 0x40);
        uint8_t record[24] = {0};
        int rc = post528_sch_reference(i, ch, &t, record);
        if (rc)
            return rc;
        rc = post528_refresh_reference(i, ch, 16, 528, polls);
        if (rc)
            return rc;
        wr(i, b + 0x10100, rd(i, b + 0x10100) | 1U);
        rc = post528_cb78_reference(i, ch, 0, 13);
        if (rc)
            return rc;
    }
    return COLD_OK;
}
