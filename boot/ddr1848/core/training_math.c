#include "training_math.h"
int training_select(uint32_t base, uint32_t pass_mask)
{
    unsigned lo = 255, hi = 0;
    for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2)
        if (pass_mask & (1u << d))
        {
            if (lo == 255)
                lo = d;
            hi = d;
        }
    if (lo == 255 || hi == 0)
        return -1;
    unsigned d = lo + 2;
    if (d > hi)
        d = hi;
    if (d > 18)
        d = 18;
    if ((base + d) & 1)
        d--;
    return (int)d;
}
uint32_t training_period(uint32_t b0, uint32_t b4)
{
    uint32_t p = b4 & 0x7ff;
    return b0 & 1 ? p : p >> 1;
}
int training_validate(const uint32_t raw[10], uint32_t p)
{
    if (!p || p > 2047)
        return -1;
    for (unsigned i = 0; i < 10; i++)
    {
        uint32_t a = (raw[i] & 1023) + (p >> 1), b = ((raw[i] >> 16) & 1023) + (p >> 1);
        if (a / p > 7 || b / p > 7)
            return -2;
    }
    return 0;
}
void training_pack_raw(const struct training_io *io, const uint32_t raw[10], uint32_t p)
{
    for (unsigned i = 0; i < 10; i++)
    {
        uint32_t x = raw[i], a = (x & 1023) + (p >> 1), b = ((x >> 16) & 1023) + (p >> 1),
                 q = p ? a / p : 0, r = p ? b / p : 0, shift = 3 * i, mask = ~(7u << shift);
        uint32_t fine = (a - q * p) | ((b - r * p) << 16);
        io->write(io->ctx, 0x8b0 + 4 * i, x);
        io->write(io->ctx, 0x910 + 4 * i, x);
        io->write(io->ctx, 0x880 + 4 * i, fine);
        io->write(io->ctx, 0x8e0 + 4 * i, fine);
        const uint32_t off[4] = {0xdd0, 0xdd8, 0xdd4, 0xddc};
        for (unsigned k = 0; k < 4; k++)
            io->write(io->ctx, off[k],
                      (io->read(io->ctx, off[k]) & mask) | ((k < 2 ? q : r) << shift));
    }
}
