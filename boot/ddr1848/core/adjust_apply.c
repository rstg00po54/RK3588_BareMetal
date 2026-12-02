#include "adjust_apply.h"
static uint32_t rd(const adjust_io *io, uint32_t a)
{
    return io->read(io->ctx, a);
}
static void wr(const adjust_io *io, uint32_t a, uint32_t v)
{
    io->write(io->ctx, a, v);
}
static uint32_t adj(uint32_t v, uint32_t d)
{
    return (d & 0x200u) ? v - (d & 0x1ffu) : v + (d & 0x1ffu);
}
static void copy8(const adjust_io *io, uint32_t src, uint32_t dst, unsigned rank)
{
    for (unsigned i = 0; i < 8; i++)
        wr(io, dst + 4 * i, rd(io, src + i * (rank ? 4 : 12)));
    wr(io, dst - 4, rd(io, src - 4)); /* original also copies preceding word */
}
int adjust_apply(const adjust_io *io, unsigned n, unsigned phase, const uint32_t delta[2])
{
    if (!io || !io->read || !io->write || !delta || n > 2 || phase > 1)
        return -1;
    for (unsigned r = 0; r < n; r++)
    {
        uint32_t d = delta[r];
        if (!phase)
        {
            copy8(io, r ? 0x770 : 0x190, r ? 0x824 : 0x7cc, r);
            copy8(io, r ? 0x794 : 0x614, r ? 0x854 : 0x7f4, r);
            wr(io, r ? 0x814 : 0x7c0, rd(io, r ? 0x764 : 0x574));
            uint32_t v = rd(io, 0x580 + r * 0x1e8);
            uint32_t lo = adj(v & 0x1ff, d);
            uint32_t packed = (v & 0x1ff0000) | lo;
            uint32_t hi = adj((packed >> 16) & 0x1ff, d >> 16);
            wr(io, 0x7c4 + r * 0x54, (packed & 0x1ff) | (hi << 16));
        }
        else
        {
            wr(io, r ? 0xdd8 : 0xdd0, rd(io, r ? 0xdc8 : 0xdc0));
            wr(io, r ? 0xddc : 0xdd4, rd(io, r ? 0xdcc : 0xdc4));
            for (unsigned i = 0; i < 10; i++)
            {
                uint32_t v = rd(io, (r ? 0x410 : 0x1f0) + 12 * i - (i == 9 ? 8 : 0));
                uint32_t lo = adj(v & 0x3ff, d), hi = adj((v >> 16) & 0x3ff, d >> 16);
                wr(io, (r ? 0x8e0 : 0x880) + 4 * i, lo | (hi << 16));
            }
            for (unsigned i = 0; i < 10; i++)
            {
                uint32_t v = rd(io, (r ? 0x500 : 0x490) + 12 * i - (i == 9 ? 8 : 0));
                wr(io, ((r && i == 9) ? 0x8e8 : (r ? 0x910 : 0x8b0)) + 4 * i, v);
            }
        }
    }
    return 0;
}
