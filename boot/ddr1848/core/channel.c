#include "channel.h"
static const uint32_t maps[2][10] = {{0x3f3f3f19, 0x70707, 0x3f3f, 0x1f000000, 0x0, 0x1f070707,
                                      0x7070707, 0x7070707, 0x7070707, 0x707},
                                     {0x3f3f3f07, 0x70707, 0x3f3f, 0x1f000000, 0x0, 0x1f080808,
                                      0x8080808, 0x8080808, 0x8080808, 0x808}};
#define RD(a) io->read(io->ctx, (a))
#define WR(a, v) io->write(io->ctx, (a), (v))
#define DEL(v) io->delay(io->ctx, (v))
#define RMW(a, m, v) WR((a), (RD(a) & (uint32_t)(m)) | (uint32_t)(v))
#define CALL(fn, a, b, c, d, e, f)                                                                 \
    do                                                                                             \
    {                                                                                              \
        const uint64_t aa[6] = {(a), (b), (c), (d), (e), (f)};                                     \
        if (io->helper(io->ctx, (fn), aa))                                                         \
            return -3;                                                                             \
    } while (0)
#define WAIT(a, m, v)                                                                              \
    do                                                                                             \
    {                                                                                              \
        unsigned k = 0;                                                                            \
        while ((RD(a) & (m)) != (v))                                                               \
        {                                                                                          \
            if (++k >= polls)                                                                      \
                return -1;                                                                         \
        }                                                                                          \
    } while (0)
int channel_lp4(const struct channel_io *io, struct channel_config *q, unsigned polls)
{
    if (!io || !q || !io->read || !io->write || !io->delay || !io->helper || !polls ||
        (q->type != 7 && q->type != 8) || q->bank || q->mode > 1 || !q->freq)
        return -2;
    unsigned seen = 0;
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        if (ch > 3 || (seen & (1u << ch)) || q->row0[ch] < 13 || q->row0[ch] > 18 ||
            q->row1[ch] > 18 || q->ranks[ch] < 1 || q->ranks[ch] > 2)
            return -2;
        seen |= 1u << ch;
    }
    if (!seen)
        return -2;
    CALL(0xbad8, q->h, q->r, 1, 0, 0, 0);
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        uint64_t b = q->b[ch], c = b + 0x10000, d = b + 0x20000, a = b + 0x30000,
                 g = q->grf[ch / 2] + 0x130 + 4 * (ch & 1), cr = q->cru[ch] + 0xa00,
                 rs = q->reset + 4 * (0x294 + ch + ch / 2);
        uint32_t mask = 1u << (6 - 4 * (ch & 1)), m2 = (ch & 1) ? 1 : 8;
        CALL(0x17bc, q->h, ch, q->bank, 24, 0, 0);
        WR(cr, 0x160016);
        DEL(10);
        WR(cr, 0x100000);
        WR(rs, mask | (mask << 16));
        WR(g, 0x80000);
        WR(cr, 0x40000);
        DEL(5);
        WR(g, 0x80008);
        DEL(5);
        WR(cr, 0x20000);
        CALL(0x175c, q->reset, ch, 1, 0, 0, 0);
        DEL(5);
        WR(rs, mask << 16);
        DEL(5);
        WR(g, 0x80000);
        WR(cr, 0x20002);
        CALL(0x6aac, q->h, ch, q->r, 1, 0, 0);
        WR(cr, 0x20000);
        WR(g, 0x80008);
        WR(rs, m2 | (m2 << 16));
        DEL(10);
        WR(rs, m2 << 16);
        DEL(50);
        CALL(0x5e38, q->h, ch, q->r, q->mode, 0, 0);
        RMW(b + 0xd0c, 0xff00ffe0, ((q->h_e8 & 255) << 16) | (q->h_ec & 31));
        RMW(c + 0x280, ~0u, 0x80000000);
        RMW(d + 4, ~0u, 0x10000);
        RMW(c + 8, ~3u, 0);
        CALL(0x32a0, q->h, ch, q->r, 0, 0, 0);
        unsigned row = (q->row0[ch] == q->row1[ch] && q->ranks[ch] != 1) ? 4 : 0;
        const uint32_t *tab = maps[row / 4];
        q->map[ch] = row;
        WR(a + 4, tab[0]);
        for (unsigned i = 1; i < 10; i++)
            WR(a + 8 + 4 * i, tab[i]);
        unsigned mx = q->row0[ch] > q->row1[ch] ? q->row0[ch] : q->row1[ch];
        if (mx > 17)
        {
            uint32_t x = RD(a + 0x1c), y = RD(a + 0x1c);
            WR(a + 0x1c, (y & 0xe0ffffff) | ((x & 31) << 24));
        }
        for (unsigned i = 18; i > mx; i--)
            RMW(a + 0x1c + ((18 - i) & 4), ~0u, 31u << (((i - 19) & 3) * 8));
        if (q->ranks[ch] == 1)
            RMW(a + 4, ~0u, 0x3f);
        else
            CALL(0xc6e8, q->h, ch, q->col[ch], q->geom8[ch], 0, 0);
        if (q->geom14[ch] && q->row0[ch] > 13)
            WR(a + 0x30, q->row0[ch] - 13);
        CALL(0x175c, q->reset, ch, 0, 0, 0, 0);
        RMW(c + 0xb84, ~0u, 2);
        RMW(d + 0x90, ~1u, 0);
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~1u, 0);
        CALL(0x2730, b, 0, 0, 0, 0, 0);
        RMW(d + 0x90, ~0u, 1);
        RMW(c + 0xb84, ~2u, 0);
        CALL(0x6aac, q->h, ch, q->r, 0, q->mode, 0);
    }
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        uint64_t b = q->b[ch], c = b + 0x10000;
        RMW(q->phy[ch] + 0xb0, ~0x20u, 0);
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~0u, 0x20);
        CALL(0x2730, b, 0, 0, 0, 0, 0);
        WAIT(c + 0x514, 1, 1);
    }
    if (q->mode)
    { /* vendor 5e34 RET at 8e78, actually before DFI loop; no side effects */
    }
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        uint64_t b = q->b[ch], c = b + 0x10000;
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~0x20u, 0);
        RMW(c + 0x510, ~0u, 1);
        CALL(0x2730, b, 0, 0, 0, 0, 0);
    }
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        uint64_t b = q->b[ch], c = b + 0x10000, p = q->phy[ch];
        WAIT(c + 0x14, 7, 1);
        if (!q->h100)
        {
            uint32_t v = RD(b + 0x508);
            CALL(0x2290, b, 1, 11, v >> 16, 0, 0);
            CALL(0x2290, b, 2, 11, (v >> 16) & ~0x70u, 0, 0);
            CALL(0x2290, b, 3, 12, v & 0xffff, 0, 0);
            v = RD(b + 0x50c);
            if (q->mode)
                CALL(0x2290, b, 3, 14, v & 0xffff, 0, 0);
            CALL(0x2290, b, 3, 22, v >> 16, 0, 0);
            RMW(c + 0x280, ~0u, 0x80000000);
            CALL(0x169c, b, 0, 0, 0, 0, 0);
            RMW(c + 0x280, 0x7fffffff, 0);
        }
        RMW(p + 0x3d0, 0xffff0000, 7);
        RMW(p + 0x3c8, 0xfffbfff3, 0x40004);
        RMW(p + 0x3c8, ~0u, 2);
        WAIT(p + 0x3cc, 1, 1);
        RMW(p + 0x3c8, 0xfffbfffd, 0);
        CALL(0x2944, q->h, ch, q->r + 0x1b4, q->bank, 2 * q->freq, 0);
    }
    CALL(0xbad8, q->h, q->r, 0, 0, 0, 0);
    for (unsigned j = 0; j < 4; j++)
    {
        unsigned ch = q->active[j];
        if (ch == 15)
            continue;
        uint64_t g = q->grf[ch / 2] + 0x130 + 4 * (ch & 1), p = q->phy[ch];
        WR(g, 0x200020);
        WR(g, 0x100010);
        RMW(p + 0xb0, ~0x60u, q->row_byte1 << 5);
        RMW(p + 0xb0, ~0u, 0x40);
        WAIT(p + 0xb4, 0x40000, 0x40000);
        WR(g, 0x100000);
        WR(g, 0x200000);
    }
    return 0;
}
