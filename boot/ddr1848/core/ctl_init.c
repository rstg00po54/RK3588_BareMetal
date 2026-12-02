#include "ctl_init.h"
#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
static uint32_t read_trace(const struct ctl_write *seed, unsigned seeds,
                           const struct ctl_write *out, unsigned n, uint32_t o)
{
    while (n)
    {
        --n;
        if (out[n].offset == o)
            return out[n].value;
    }
    while (seeds)
    {
        --seeds;
        if (seed[seeds].offset == o)
            return seed[seeds].value;
    }
    return 0;
}
#define RD(o) read_trace(seed, seeds, out, (unsigned)n, (o))
#define W(o, v)                                                                                    \
    do                                                                                             \
    {                                                                                              \
        uint32_t val = (v);                                                                        \
        out[n++] = (struct ctl_write){(o), val};                                                   \
    } while (0)
#define RMW(o, m, v) W((o), (RD(o) & (m)) | (v))
#define CW(o, v) W(0x10000u + (o), (v))
#define CRMW(o, m, v) RMW(0x10000u + (o), (m), (v))
static uint32_t q(uint32_t x, uint32_t d)
{
    return ((d ? x / d : 0) + 1023u) / 1024u + 1u;
}
int ctl_init_lp4(const uint32_t *p, uint32_t *t, uint32_t h0, uint32_t h4, uint32_t freq,
                 uint32_t ranks, uint32_t geom_c, uint32_t geom10, uint32_t mode, uint32_t header14,
                 const uint8_t *row, const struct ctl_write *seed, unsigned seeds,
                 struct ctl_write *out)
{
    if (!p || !t || !row || !out || (!seed && seeds) || (P(0x28) != 7 && P(0x28) != 8))
        return -1;
    int n = 0;
    uint32_t initial = RD(0x5a4);
    n = ctl_pack_lp4(p, t, h0, h4, 0, row, initial, out);
    if (n < 0)
        return n;
    if (!mode || !geom10)
        CRMW(0x280, ~0u, 0x20000000u);
    uint32_t m = (ranks == 2 ? 0x03000000u : 0x01000000u) | (P(0x34) == 16 ? 0x80000u : 0x40000u) |
                 (!geom_c ? 0x1000u : 0) | 2u;
    CW(0, m);
    CW(0x200, h4 ? 0x136u : 0u);
    CW(0x288, 1);
    CW(0x508, 0x80008000u);
    CW(0xc94, (P(0x44) ? 5u : 1u) | (P(0x48) ? 2u : 0));
    uint32_t d = freq / 24u;
    CW(0xd00, (q(T(0x14), d) << 16) | q(T(0xc), d));
    CW(0xd04, q(T(0x18), d) << 16);
    CRMW(0x380, ~4u, ((header14 >> 3) & 1u) << 2);
    CRMW(0x394, 0xcfffffffu, 0);
    CRMW(0xc90, 0xff000fffu, 0xf000);
    CRMW(0x184, ~0u, 1);
    CRMW(0x500, 0xffeefeeeu, 0x00100011u);
    CW(0x18c, 0);
    CRMW(0x510, ~0u, 4);
    if (h0)
    {
        CW(0x104, 1);
        CW(0x108, 1);
        CRMW(0x118, ~1u, 0);
    }
    CRMW(0x518, ~0u, 1);
    for (uint32_t bank = 0; bank < 4; ++bank)
        RMW((bank << 20) + 0x804, 0xfff00000u, 0xf0000u);
    CRMW(0x510, ~0u, 4);
    return n;
}
