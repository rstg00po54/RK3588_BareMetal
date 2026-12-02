#include "map.h"
static uint32_t sh(uint32_t x, uint32_t n)
{
    return x << (n & 31);
}
static uint64_t pow2(uint32_t n)
{
    return UINT64_C(1) << (n & 63);
}
uint64_t rank_capacity(const uint32_t *g, uint32_t rank, uint32_t type)
{
    uint32_t base = g[3] + g[1] + g[2] + (type ? 0u : 1u + (g[4] == 0));
    uint64_t a = pow2(base + g[6]), b = 0, c = 0, d = 0;
    if (g[0] > 1)
    {
        b = pow2(base + g[7]);
        if (g[0] == 4)
        {
            c = pow2(base + g[8]);
            d = pow2(base + g[9]);
        }
    }
    switch (rank)
    {
        case 0:
            return a;
        case 1:
            return b;
        case 2:
            return c;
        case 3:
            return d;
        default:
            return a + b + c + d;
    }
}
int channel_map(const map_io *io, const map_input *p)
{
    uint32_t n = 1, sel = p->selector, m = p->g[0][14],
             mask = m == 0  ? 0x0ffffc00
                    : m > 4 ? 0x1ffff000
                            : 0x0ffff800;
    uint32_t mode = m & ~4u, base = 0, ext = 0, v;
    uint64_t a = p->grf0, b = p->grf1;
#define W(addr, x) io->write(io->ctx, (addr), (x))
#define R(addr) io->read(io->ctx, (addr))
    for (unsigned i = 1; i < 4; i++)
        if (p->active[i] != 15)
        {
            n++;
            if (p->g[i][14] != m || p->g[i][6] != p->g[0][6] || p->g[i][7] != p->g[0][7])
            {
                sel = 255;
                break;
            }
        }
    if (n == 1)
        sel = 255;
    if (sel == 5 && m != 2)
    {
        sel = m == 6 ? 5 : 4;
    }
    if (sel > 5)
    {
        uint64_t cap;
        W(a + 0x300, 0);
        W(b + 0x240, 0);
        if (p->g[0][0] == 2 && m <= 3)
            cap = UINT64_C(0x200000000);
        else
        {
            cap = rank_capacity(p->g[0], 15, p->type);
            if (p->g[0][5])
                cap = (cap * 3) >> 2;
        }
        switch (cap >> 20)
        {
            case 256:
                v = 7;
                break;
            case 512:
                v = 4;
                break;
            case 1024:
                v = 3;
                break;
            case 1536:
                v = 8;
                break;
            case 2048:
                v = 2;
                break;
            case 3072:
                v = 6;
                break;
            case 4096:
                v = 1;
                break;
            case 6144:
                v = 5;
                break;
            default:
                v = 0;
                break;
        }
        W(p->grf2 + 0x10, 0x01f00000 | (v << 4));
        W(0xfd59800c, 0x001f0000 | v);
    }
    else
    {
        base = (mode == 2 ? 5u : 4u) - sel;
        if (base > 5)
            base = 5;
        ext = n == 2 ? 8 : 0;
        v = sh(sel + ext, 4) | (base << 12) | (m << 8) | 1;
        W(a + 0x300, v);
        W(b + 0x240, v);
        W(a + 0x314, (p->table[0] & mask) | sh(8, sel));
        W(a + 0x318, n == 2 ? 0 : ((p->table[1] & mask) | sh(16, sel)));
        sel += base + (n == 2 ? 0 : 1);
        if (mode == 2)
        {
            W(a + 0x304, 0);
            W(a + 0x308, (p->table[3] & mask) | sh(16, sel));
            W(a + 0x30c, (p->table[4] & mask) | sh(32, sel));
            W(a + 0x310, (p->table[5] & mask) | sh(64, sel));
            W(a + 0x31c, m == 2 ? 0 : ((p->table[6] & mask) | sh(128, sel)));
        }
        else
        {
            W(a + 0x304, (p->table[2] & mask) | sh(16, sel));
            W(a + 0x308, (p->table[3] & mask) | sh(32, sel));
            W(a + 0x30c, (p->table[4] & mask) | sh(64, sel));
            W(a + 0x310, mode ? ((p->table[5] & mask) | sh(128, sel)) : 0);
            W(a + 0x31c, m <= 3 ? 0 : ((p->table[6] & mask) | sh(m == 4 ? 128 : 256, sel)));
        }
        for (unsigned off = 4; off <= 28; off += 4)
        {
            v = R(a + 0x300 + off);
            W(b + 0x240 + off, v);
        }
        W(p->grf2 + 0x10, 0x01f00000);
        W(0xfd59800c, 0x001f0000);
    }
    /* Original prints these MMIO values. Keep the reads, omit UART. */
    (void)R(a + 0x300);
    (void)R(a + 0x300);
    (void)R(a + 0x314);
    (void)R(a + 0x318);
    (void)R(a + 0x304);
    (void)R(a + 0x308);
    (void)R(a + 0x30c);
    (void)R(a + 0x310);
    (void)R(a + 0x31c);
    return 0;
#undef W
#undef R
}
