#include "post528_recovered.h"
int lp4x_posttrain_grf(uint32_t, uint32_t, uint32_t *);
static uint32_t rd(const struct cold_io *i, uintptr_t a)
{
    return i->read(i->ctx, a);
}
static void wr(const struct cold_io *i, uintptr_t a, uint32_t v)
{
    i->write(i->ctx, a, v);
}
static int valid(const struct cold_io *i, unsigned ch)
{
    return i && i->read && i->write && ch < 4;
}
/* v1.18 2748..292c, type8 and fixed single-rank geometry, FSP0.
 * The original 0xdec computes density; for this geometry row14..18
 * is 256..4096 MiB. Preserve original OR semantics, including spill. */
int post528_refresh_reference(const struct cold_io *i, unsigned ch, unsigned row, unsigned freq,
                              unsigned polls)
{
    if (!valid(i, ch) || !i->delay_us || row < 14 || row > 18 || freq < 24 || freq > 2400 || !polls)
        return COLD_BAD_ARG;
    uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, c = b + 0x10000;
    unsigned short_ns = row == 14 ? 60 : 90;
    unsigned alternate_ns = row == 14 ? 60 : row == 15 ? 90 : row == 16 ? 140 : 190;
    unsigned long_ns = row == 14 ? 130 : row == 15 ? 180 : row == 16 ? 280 : 380;
    unsigned a = ((rd(i, c + 0x200) & 0x100 ? alternate_ns : long_ns) * freq + 999) / 1000;
    unsigned t = ((long_ns + 7) * freq + freq / 2 + 999) / 1000;
    if (t < 2)
        t = 2;
    unsigned z = (short_ns * freq + 999) / 1000;
    wr(i, c + 0xc80, 0);
    wr(i, b + 0x604, (rd(i, b + 0x604) & 0xfffff000U) | a);
    wr(i, b + 0x38, (rd(i, b + 0x38) & 0xffffff00U) | t);
    wr(i, b + 0x608, (rd(i, b + 0x608) & 0xff00ffffU) | (z << 16));
    wr(i, c + 0xc80, 1);
    while (polls--)
    {
        if (rd(i, c + 0xc84) & 1)
            return COLD_OK;
        if (polls)
            i->delay_us(i->ctx, 1);
    }
    return COLD_TIMEOUT;
}
/* v1.18 cb78..ccb0, fixed single rank, bank0. e8/ec are descriptor
 * words, not inferred boolean hardware capability. The first test
 * in cc1c reads them together as a 64-bit value. */
int post528_cb78_reference(const struct cold_io *i, unsigned ch, uint32_t e8, uint32_t ec)
{
    if (!valid(i, ch))
        return COLD_BAD_ARG;
    uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, c = b + 0x10000,
              p = 0xfe0c0000UL + ch * 0x10000UL;
    uintptr_t g = (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1);
    uint32_t v;
    if ((rd(i, c + 8) & 3) || lp4x_posttrain_grf(rd(i, b + 8), rd(i, b + 0x580), &v))
        return COLD_BAD_ARG;
    wr(i, g + 0x18, 0xffff0000U | v);
    wr(i, g + 4, 0x001f0017);
    wr(i, g + 0x24, (rd(i, c + 0x100) & 1) ? 0x2fff2fff : 0x2fff2000);
    wr(i, (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x130 + 4 * (ch & 1), 0x40004000);
    wr(i, p + 0xe04, rd(i, p + 0xe04) | 0x80000000U);
    if (e8 || ec)
        wr(i, c + 0x180, rd(i, c + 0x180) | 0x200U);
    wr(i, c + 0x180, (rd(i, c + 0x180) & 0xffffff0fU) | (ec ? 0x10U : 0));
    wr(i, c + 0x180, (rd(i, c + 0x180) & 0xfffffff0U) | (e8 ? 1U : 0));
    return COLD_OK;
}
