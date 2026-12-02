/* Scoped b98c/cd78 latency publication for the measured 528 MHz path.
 * Does not restore unknown training state or alter firewall permissions. */
#include "cold_steps.h"
int lp4x_posttrain_grf(uint32_t, uint32_t, uint32_t *);
int post528_grf(const struct cold_io *i, unsigned mask)
{
    if (!i || !i->read || !i->write || mask != 15)
        return COLD_BAD_ARG;
    uintptr_t g[4];
    uint32_t v[4];
    /* All checks before any write: fixed observed timing bank and geometry. */
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL;
        g[ch] = (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18;
        if (i->read(i->ctx, b + 0x10000) != 0x01080002 || (i->read(i->ctx, b + 0x10014) & 7) != 1 ||
            (i->read(i->ctx, b + 0x10008) & 3) != 0 || (i->read(i->ctx, g[ch]) & 0xffff) != 0)
            return COLD_BAD_ARG;
        uint32_t tmg = i->read(i->ctx, b + 8), dfi = i->read(i->ctx, b + 0x580);
        if (tmg != 0x060a1817 || dfi != 0x07110204 || lp4x_posttrain_grf(tmg, dfi, &v[ch]) ||
            v[ch] != 4)
            return COLD_BAD_ARG;
    }
    for (unsigned ch = 0; ch < 4; ch++)
    {
        i->write(i->ctx, g[ch], 0xffff0000U | v[ch]);
        if ((i->read(i->ctx, g[ch]) & 0xffff) != v[ch])
            return -8;
    }
    return 0;
}
