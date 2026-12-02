#include "adjust_full.h"
#include "adjust_sample.h"
#define RD(o) io->phy.read(ctx, (o))
#define WR(o, v) io->phy.write(ctx, (o), (v))
#define RM(o, k, v) WR(o, (RD(o) & (uint32_t)(k)) | (uint32_t)(v))
#define DELAY() io->delay(ctx, 1)
#define PULSE() io->pulse(ctx)
int adjust_3af4(const adjust_full_io *io, unsigned type, unsigned freq, unsigned n, uint32_t t44,
                uint32_t t1ec, uint16_t *out0, uint16_t *out1, unsigned polls,
                uint32_t *reject_mask)
{
    if (reject_mask)
        *reject_mask = 0;
    if (!io || !io->phy.read || !io->phy.write || !io->enter || !io->leave || !io->delay ||
        !io->pulse || n > 2 || !polls)
        return -2;
    if (freq <= 1599 && !out0 && !out1)
        return 0;
    void *ctx = io->phy.ctx;
    unsigned saved = io->enter(ctx);
    unsigned bit = RD(4) & 0x400000u;
    if (bit)
        RM(4, ~0x400000u, 0);
    RM(0xb0, ~0u, 0x800000);
    if (type == 9)
    {
        RM(0xa24, 0xffffff87u, 0);
        RM(0x684, ~0u, 0x10);
    }
    else
    {
        RM(0xaec, ~0u, 0x8d000);
        RM(0x6a4, 0xffe0ffffu, t44 << 16);
        RM(0x6a4, 0x7fffffffu, 0);
        RM(0x688, 0xff03ffffu, t1ec << 18);
        RM(0x684, ~0x80u, 0);
    }
    for (unsigned p = 0; p < 2; p++)
    {
        uint16_t *out = p ? out1 : out0;
        if ((out0 || out1) && !out)
            continue;
        uint32_t d[2] = {0, 0};
        unsigned ok = 1;
        for (unsigned r = 0; r < n; r++)
        {
            RM(0x688, 0xfcffffffu, 0x1000000u << r);
            if (type == 9)
                RM(0xa24, ~0u, 1);
            uint32_t start = p ? 4 : 2;
            RM(0x684, ~0u, start);
            unsigned remaining = polls;
            do
            {
                if (!remaining--)
                    return -3;
            } while (!(RD(0x684) & 1));
            RM(0x684, ~start, 0);
            d[r] = RD(p ? 0x690 : 0x68c);
            uint32_t a = RD(0x69c), b = RD(0x6a0);
            if (type == 9)
                RM(0xa24, ~1u, 0);
            if (!adjust_sample_valid(d[r], a, b, r, p))
            {
                ok = 0;
                if (reject_mask)
                    *reject_mask |= 1u << (2 * p + r);
                break;
            }
            PULSE();
            if (out)
            {
                out[2 + 2 * r] = (a & 1023) + (b & 1023);
                out[3 + 2 * r] = ((a >> 16) & 1023) + ((b >> 16) & 1023);
            }
        }
        if (ok && !out0 && !out1)
        {
            adjust_apply(&io->phy, n, p, d);
            RM(4, ~0u, p ? 0x20 : 8);
            RM(0x10, ~0u, p ? 0x200 : 0x100);
            DELAY();
            RM(0x10, ~(p ? 0x200u : 0x100u), 0);
        }
    }
    RM(4, ~0u, 5);
    DELAY();
    RM(4, ~5u, 0);
    RM(0xb0, ~0x800000u, 0);
    if (bit)
        RM(4, ~0u, 0x400000u);
    PULSE();
    RM(0x10, ~0u, 0x40);
    WR(0x694, 0);
    WR(0x698, 0);
    RM(0x10, ~0x40u, 0);
    PULSE();
    io->leave(ctx, saved);
    return 0;
}
