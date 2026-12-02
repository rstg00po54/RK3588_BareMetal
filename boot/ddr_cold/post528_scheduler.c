#include "post528_scheduler.h"
static void field(uint8_t *p, unsigned mask, uint32_t v)
{
    *p = (uint8_t)((*p & ~mask) | (v & mask));
}
static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
/* Original c6ec, type8 path, divisor 2. Unsigned arithmetic and byte masks
 * preserve the original AArch64 W-register wrap and bitfield insertion. */
int post528_sch_calculate(const struct post528_sch_input *t, uint8_t r[24])
{
    if (!t || !r || t->param40 > 1 || t->table13 > 255)
        return COLD_BAD_ARG;
    uint32_t sum = t->t24 + t->t28, half = t->t1f0 / 2;
    uint32_t gap = t->table13 + 4;
    if (gap < t->t6c)
        gap = t->t6c;
    field(r + 0, 0x3f, t->t40 / 2);
    field(r + 1, 0x3f, (sum + t->t38 - half) / 2);
    field(r + 2, 0x3f, (sum + t->t30 + t->t1ec) / 2);
    r[3] = (uint8_t)((sum + half + t->t1e8) / 2 + 0x3c);
    field(r + 4, 0x1f,
          (t->param40 ? (t->t1e8 + 2 - t->ta8 - t->tc8 + gap) : (gap - t->t1ec + t->t1e8 + 3)) / 2);
    field(r + 5, 0x1f, (t->t1ec + t->t4c + 1) / 2);
    field(r + 6, 0xf, t->t44 / 2);
    field(r + 7, 0x3f, t->t5c / 2);
    field(r + 8, 0xf, 4);
    field(r + 9, 0x3f, 12);
    field(r + 16, 0xf7, 0x11);
    field(r + 17, 0x7f, 0x11);
    field(r + 20, 0x7f, 0x2c);
    field(r + 12, 0x7, t->t48 / 2);
    field(r + 12, 0xf8, (uint32_t)r[5] << 3);
    field(r + 13, 0xf, r[6]);
    return COLD_OK;
}
int post528_sch_reference(const struct cold_io *io, unsigned ch, const struct post528_sch_input *t,
                          uint8_t r[24])
{
    if (!io || !io->read || !io->write || ch >= 4)
        return COLD_BAD_ARG;
    /* Original reads MSTR but only uses derived width on the non-type8 branch. */
    (void)io->read(io->ctx, 0xf7010000UL + ch * 0x1000000UL);
    int rc = post528_sch_calculate(t, r);
    if (rc)
        return rc;
    uintptr_t base = 0xfe000000UL + ch * 0x2000UL;
    static const unsigned offsets[] = {0x10, 0x14, 0x18, 0x20, 0x24, 0x1c};
    for (unsigned j = 0; j < 6; j++)
        io->write(io->ctx, base + offsets[j], word(r + offsets[j] - 0x10));
    return COLD_OK;
}
